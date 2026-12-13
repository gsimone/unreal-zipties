// clang++ -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Werror Tests/RouterTests.cpp -o /tmp/router && /tmp/router
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#define min(a,b) DO_NOT_USE_WINDOWS_MIN
#define max(a,b) DO_NOT_USE_WINDOWS_MAX
#include "../ZipTies/Source/ZipTies/Private/ZipRouter.h"
#undef min
#undef max

using namespace ZipRouter;

static bool Hits(Point A, Point B, Box R)
{
    return std::max(A.X, B.X) > R.Left && std::min(A.X, B.X) < R.Right
        && std::max(A.Y, B.Y) > R.Top && std::min(A.Y, B.Y) < R.Bottom;
}

static std::vector<Route> Check(const std::vector<Box>& Boxes, const std::vector<Wire>& Wires, float Pitch = 12)
{
    auto Routes = Solve(Boxes, Wires, Pitch);
    assert(Routes.size() == Wires.size());
    for (int I = 0; I < int(Routes.size()); ++I)
    {
        const Wire& W = Wires[I];
        const Route& R = Routes[I];
        if (R.Tie >= 0)
        {
            assert(R.Grip > 0 && R.Grip + 1 < int(R.Points.size()));
            const Point P = R.Points[R.Grip];
            const Point A = R.Points[R.Grip - 1], B = R.Points[R.Grip + 1];
            assert(A.Y == P.Y && P.Y == B.Y && (A.X - P.X) * (B.X - P.X) < 0);
            int Neighbors = 0;
            for (const Route& Other : Routes)
            {
                if (Other.Tie != R.Tie || &Other == &R) continue;
                const Point Q = Other.Points[Other.Grip];
                assert(P.X == Q.X && std::abs(P.Y - Q.Y) >= Pitch - 0.001f);
                ++Neighbors;
            }
            assert(Neighbors > 0);
        }
        else assert(R.Grip == -1);

        if (R.Points.empty()) continue;
        assert(R.Points.front().X > W.Start.X && R.Points.front().Y == W.Start.Y);
        assert(R.Points.back().X < W.End.X && R.Points.back().Y == W.End.Y);
        Point A = W.Start;
        for (int J = 0; J <= int(R.Points.size()); ++J)
        {
            const bool Last = J == int(R.Points.size());
            const Point B = Last ? W.End : R.Points[J];
            assert(std::isfinite(B.X) && std::isfinite(B.Y));
            assert((A.X == B.X) != (A.Y == B.Y));
            for (int K = 0; K < int(Boxes.size()); ++K)
            {
                if ((J == 0 && K == W.Source) || (Last && K == W.Target)) continue;
                assert(!Hits(A, B, Boxes[K]));
            }
            A = B;
        }
    }
    return Routes;
}

static float Rail(const Route& R)
{
    assert(R.Tie >= 0);
    return R.Points[R.Grip].Y;
}

int main()
{
    assert(Check({}, {}).empty());
    std::vector<Box> Boxes{{0, 0, 100, 120}, {160, 0, 260, 120}};
    std::vector<Wire> Wires{{{96, 30}, {164, 30}, 0, 1}};
    assert(Check(Boxes, Wires)[0].Points.empty());
    for (int I = 1; I < 4; ++I)
    {
        const float Y = 30.f + 22 * I;
        Wires.push_back({{96, Y}, {164, Y}, 0, 1});
        auto Routes = Check(Boxes, Wires);
        for (int J = 1; J <= I; ++J)
            assert(Rail(Routes[J]) - Rail(Routes[J - 1]) == 12);
    }

    // Shuffled fanout over a wall; the inner elbow must turn last.
    Boxes = {{0, 0, 140, 100}, {900, 0, 1040, 100}, {370, -160, 640, 200}};
    Wires = {{{140, 40}, {900, 60}, 0, 1}, {{140, 40}, {900, 30}, 0, 1},
             {{140, 40}, {900, 45}, 0, 1}};
    auto Fan = Check(Boxes, Wires);
    assert(Rail(Fan[1]) + 12 == Rail(Fan[2]) && Rail(Fan[2]) + 12 == Rail(Fan[0]));
    assert(Rail(Fan[1]) > 200 && Fan[1].Points.front().X > Fan[0].Points.front().X);
    auto Single = Check(Boxes, {Wires[0]});
    assert(!Single[0].Points.empty() && Single[0].Tie == -1);
    for (Wire& W : Wires)
    {
        std::swap(W.Start, W.End);
        std::swap(W.Source, W.Target);
    }
    auto Loop = Check(Boxes, Wires);
    assert(Rail(Loop[1]) > Rail(Loop[2]) && Rail(Loop[2]) > Rail(Loop[0]));

    // Two separate bundles and a narrow exit between the node and the wall.
    Boxes = {{0, 0, 100, 100}, {400, 0, 500, 100}, {120, 0, 320, 100},
             {0, 500, 100, 600}, {400, 500, 500, 600}};
    Wires = {{{100, 50}, {400, 40}, 0, 1}, {{100, 550}, {400, 540}, 3, 4},
             {{100, 50}, {400, 60}, 0, 1}, {{100, 550}, {400, 560}, 3, 4}};
    auto Split = Check(Boxes, Wires);
    assert(Split[0].Tie >= 0 && Split[1].Tie >= 0 && Split[0].Tie != Split[1].Tie);
    Boxes.push_back({95, 0, 110, 100});
    assert(Check(Boxes, Wires)[0].Points.empty());

    // Different destinations at different X; the lower target's approach
    // has to pass the first box before dropping to its input.
    Boxes = {{0, -50, 100, 50}, {360, -60, 520, 60}, {690, 110, 800, 210},
             {570, -190, 710, -95}};
    Wires = {{{100, 0}, {690, 160}, 0, 2}, {{100, 0}, {360, 0}, 0, 1},
             {{100, 0}, {570, -120}, 0, 3}};
    auto Fork = Check(Boxes, Wires);
    assert(Rail(Fork[2]) < Rail(Fork[1]) && Rail(Fork[1]) < Rail(Fork[0]));
    assert(Fork[0].Points[Fork[0].Grip].X < 360);

    // Separate right-to-left links do not share a corridor.
    Boxes = {{0, 0, 80, 60}, {300, 0, 380, 60}, {600, 0, 680, 60}, {900, 0, 980, 60}};
    Wires = {{{380, 30}, {0, 30}, 1, 0}, {{980, 30}, {600, 30}, 3, 2}};
    auto Separate = Check(Boxes, Wires);
    for (const auto& R : Separate) assert(!R.Points.empty() && R.Tie == -1);

    std::mt19937 Random(153);
    for (int Trial = 0; Trial < 500; ++Trial)
    {
        Boxes = {{-100, -60, 0, 60}, {600, -60, 700, 60}};
        for (int K = 0; K < 10; ++K)
        {
            const float X = 20.f + Random() % 470, Y = float(Random() % 500) - 250;
            Boxes.push_back({X, Y, X + 90, Y + 120});
        }
        Wires.clear();
        for (int K = 0; K < 4; ++K)
            Wires.push_back({{0, 0}, {600, float(Random() % 100) - 50}, 0, 1});
        auto Result = Check(Boxes, Wires, 9.5f);
        for (const auto& R : Result) assert(R.Tie == 0);
    }
    std::puts("ZipRouter tests passed");
}
