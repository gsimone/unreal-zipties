#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace ZipRouter
{
struct Point { float X, Y; };
struct Box { float Left, Top, Right, Bottom; };
struct Wire { Point Start, End; int Source, Target; };
struct Route
{
    std::vector<Point> Points;
    int Tie = -1;
    int Grip = -1;
};

namespace Detail
{
inline float Low(float A, float B) { return A < B ? A : B; }
inline float High(float A, float B) { return A > B ? A : B; }

struct Router
{
    const std::vector<Box>& Boxes;
    const std::vector<Wire>& Wires;
    float Pitch;
    std::vector<Route>& Routes;

    float Edge(Point Pin, int Node, float Side) const
    {
        if (Node < 0 || Node >= int(Boxes.size())) return Pin.X;
        return Side > 0 ? High(Pin.X, Boxes[Node].Right) : Low(Pin.X, Boxes[Node].Left);
    }

    // Find an escape column for a horizontal stub, vertical elbow and horizontal rail.
    // Reflect the target side so both searches go outward in increasing X.
    bool Approach(Point Pin, int Node, float Side, Point Grip, float Run, float Pad,
                  float Stub, float Spread, float Offset, float& Column) const
    {
        const float X = Side * Pin.X;
        const float G = Side * Grip.X;
        const float EdgeX = Side * Edge(Pin, Node, Side);
        float Lo = EdgeX + Pad;
        float Hi = G - Run;
        if (Run < 0)
        {
            Lo = High(Lo, Hi);
            Hi = Lo + Stub + Spread;
        }
        if (Hi < Lo) return false;

        // Obstacles at socket or rail height limit the reachable interval.
        // Those strictly between the two heights cut holes in it.
        struct Interval { float A, B; };
        std::vector<Interval> Holes;
        for (int I = 0; I < int(Boxes.size()); ++I)
        {
            const Box& B = Boxes[I];
            const float Top = B.Top - Pad, Bottom = B.Bottom + Pad;
            if (Top >= High(Pin.Y, Grip.Y) || Bottom <= Low(Pin.Y, Grip.Y)) continue;
            const float A = (Side > 0 ? B.Left : -B.Right) - Pad;
            const float Z = (Side > 0 ? B.Right : -B.Left) + Pad;
            const bool AtPin = Top < Pin.Y && Pin.Y < Bottom;
            const bool AtRail = Top < Grip.Y && Grip.Y < Bottom;
            if (AtPin && I != Node && Z > X) Hi = Low(Hi, A);
            if (AtRail)
            {
                if (A >= G) Hi = Low(Hi, A);
                else if (Z <= G) Lo = High(Lo, Z);
                else return false;
            }
            if (!AtPin && !AtRail && A < Hi && Z > Lo)
                Holes.push_back({A, Z});
            if (Hi < Lo) return false;
        }

        // Miter both turns: upper lanes reach farther out when turning down.
        const float Shift = Grip.Y > Pin.Y ? -Offset : Offset;
        const float Ideal = EdgeX + Stub;
        float Best = -1;
        auto TryGap = [&](float A, float B)
        {
            if (A > B) return;
            const float Scale = Spread > 0 ? Low(1, (B - A) / (2 * Spread)) : 1;
            const float Half = Spread * Scale;
            const float T = High(A + Half, Low(B - Half, Ideal)) + Shift * Scale;
            const float Error = std::abs(T - Ideal - Shift);
            if (Best < 0 || Error < Best)
            {
                Best = Error;
                Column = Side * High(A, Low(B, T));
            }
        };
        std::sort(Holes.begin(), Holes.end(), [](Interval A, Interval B) { return A.A < B.A; });
        for (Interval H : Holes)
        {
            TryGap(Lo, Low(Hi, H.A));
            Lo = High(Lo, H.B);
        }
        TryGap(Lo, Hi);
        return Best >= 0;
    }

    bool Bundle(const std::vector<int>& Ids, int Tie) const
    {
        const int Count = int(Ids.size());
        const Wire& First = Wires[Ids.front()];
        float Left = Edge(First.Start, First.Source, 1);
        float Right = Edge(First.End, First.Target, -1);
        float Mean = 0;
        for (int I : Ids)
        {
            const Wire& W = Wires[I];
            Left = High(Left, Edge(W.Start, W.Source, 1));
            Right = Low(Right, Edge(W.End, W.Target, -1));
            Mean += (W.Start.Y + W.End.Y) * 0.5f;
        }
        Mean /= float(Count);
        const float Mid = (Left + Right) * 0.5f;
        const bool Forward = Right > Left + 10;
        const float Run = Forward ? Low(30, (Right - Left) * 0.16f) : -20;
        const float Stub = Forward ? Low(60, (Right - Left) * 0.21f) : 48;
        const float Direction = Forward ? 1.f : -1.f;
        const float Spread = float(Count - 1) * Pitch * 0.5f;

        struct Lane { float A, Y, B; };
        std::vector<Lane> Trial(Count), Best;
        float BestCost = -1;
        const float Margin = Forward ? Low(14, High(3, (Right - Left) * 0.15f)) : 14;
        for (float Pad : {Margin, 3.f})
        {
            // Candidate centerlines: balanced, aligned to a pin, or tangent
            // to a padded obstacle with enough clearance for the entire ribbon.
            std::vector<float> Rows{Mean};
            for (int J = 0; J < Count; ++J)
            {
                const Wire& W = Wires[Ids[J]];
                const float Shift = Direction * (float(J) * Pitch - Spread);
                Rows.push_back(W.Start.Y - Shift);
                Rows.push_back(W.End.Y - Shift);
            }
            for (const Box& B : Boxes)
            {
                Rows.push_back(B.Top - Pad - Spread - 1);
                Rows.push_back(B.Bottom + Pad + Spread + 1);
            }
            std::sort(Rows.begin(), Rows.end(), [Mean](float A, float B)
            {
                const float DA = std::abs(A - Mean), DB = std::abs(B - Mean);
                return DA == DB ? A < B : DA < DB;
            });
            Rows.erase(std::unique(Rows.begin(), Rows.end()), Rows.end());
            for (float Y : Rows)
            {
                // The sum of absolute vertical legs bounds twice the center shift.
                const float ShiftCost = std::abs(Y - Mean) * float(Count);
                if (BestCost >= 0 && 2 * ShiftCost >= BestCost) break;
                float Cost = 0.15f * ShiftCost;
                int J = 0;
                for (; J < Count; ++J)
                {
                    const Wire& W = Wires[Ids[J]];
                    const float Offset = float(J) * Pitch - Spread;
                    Lane& L = Trial[J];
                    L.Y = Y + Direction * Offset;
                    Cost += std::abs(W.Start.Y - L.Y) + std::abs(W.End.Y - L.Y);
                    if (BestCost >= 0 && Cost >= BestCost) break;
                    if (!Approach(W.Start, W.Source, 1, {Mid, L.Y}, Run, Pad, Stub, Spread, Offset, L.A)
                     || !Approach(W.End, W.Target, -1, {Mid, L.Y}, Run, Pad, Stub, Spread, Offset, L.B))
                        break;
                    if (!Forward) Cost += 2 * (L.A - L.B);
                }
                if (J == Count && (BestCost < 0 || Cost < BestCost))
                {
                    BestCost = Cost;
                    Best = Trial;
                }
            }
            if (!Best.empty()) break;
        }
        if (Best.empty()) return false;

        for (int J = 0; J < Count; ++J)
        {
            const Wire& W = Wires[Ids[J]];
            const Lane& L = Best[J];
            Route& R = Routes[Ids[J]];
            if (W.Start.Y != L.Y) R.Points.push_back({L.A, W.Start.Y});
            R.Points.push_back({L.A, L.Y});
            if (Count > 1)
            {
                R.Tie = Tie;
                R.Grip = int(R.Points.size());
                R.Points.push_back({Mid, L.Y});
            }
            R.Points.push_back({L.B, L.Y});
            if (W.End.Y != L.Y) R.Points.push_back({L.B, W.End.Y});
        }
        return true;
    }

    bool NeedsDetour(const Wire& W) const
    {
        if (W.End.X <= W.Start.X) return true;
        for (int I = 0; I < int(Boxes.size()); ++I)
        {
            const Box& B = Boxes[I];
            if (I != W.Source && I != W.Target && B.Right > W.Start.X && B.Left < W.End.X
                && B.Bottom > Low(W.Start.Y, W.End.Y) && B.Top < High(W.Start.Y, W.End.Y))
                return true;
        }
        return false;
    }
};
} // namespace Detail

inline std::vector<Route> Solve(const std::vector<Box>& Boxes, const std::vector<Wire>& Wires, float Spacing)
{
    std::vector<Route> Routes(Wires.size());
    Detail::Router Router{Boxes, Wires, Detail::High(1, Spacing), Routes};
    std::vector<int> Pending;
    for (int I = 0; I < int(Wires.size()); ++I)
        Pending.push_back(I);
    std::sort(Pending.begin(), Pending.end(), [&](int I, int J)
    {
        const Wire& A = Wires[I];
        const Wire& B = Wires[J];
        if (A.Start.Y != B.Start.Y) return A.Start.Y < B.Start.Y;
        if (A.End.Y != B.End.Y) return A.End.Y < B.End.Y;
        return I < J;
    });

    // Seed by port order. Share a socket bank or a nearby overlapping span.
    // Peel off outliers if the whole ribbon cannot find a clear track.
    int Tie = 0;
    while (!Pending.empty())
    {
        const Wire& Seed = Wires[Pending.front()];
        std::vector<int> Group{Pending.front()};
        float Left = Seed.Start.X, Right = Seed.End.X;
        for (int I : Pending)
        {
            if (I == Pending.front()) continue;
            const Wire& W = Wires[I];
            const bool Shared = (W.Source >= 0 && W.Source == Seed.Source)
                             || (W.Target >= 0 && W.Target == Seed.Target);
            if (!Shared && (std::abs(W.Start.Y - Seed.Start.Y) > 200
                         || std::abs(W.End.Y - Seed.End.Y) > 200)) continue;
            const float A = Detail::High(Left, W.Start.X);
            const float B = Detail::Low(Right, W.End.X);
            if (Seed.End.X > Seed.Start.X + 10)
            {
                if (B <= A + 10) continue;
            }
            else if (W.End.X > W.Start.X + 10 || (!Shared &&
                     Detail::High(Seed.End.X, W.End.X) > Detail::Low(Seed.Start.X, W.Start.X)))
                continue;
            Group.push_back(I);
            Left = A;
            Right = B;
        }
        while (Group.size() > 1 && !Router.Bundle(Group, Tie))
            Group.pop_back();
        if (Group.size() > 1) ++Tie;
        else if (Router.NeedsDetour(Seed)) Router.Bundle(Group, -1);
        for (int I : Group)
            Pending.erase(std::find(Pending.begin(), Pending.end(), I));
    }
    return Routes;
}
} // namespace ZipRouter
