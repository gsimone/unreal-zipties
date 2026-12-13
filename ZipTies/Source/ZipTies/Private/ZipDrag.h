#pragma once

namespace ZipDrag
{
// Grip X slides along the common rail. Leave enough flat cable for the band;
// even on a tight rail the original location must remain reachable.
struct Bounds
{
    float Left = -1.e9f, Right = 1.e9f;

    void Limit(float A, float B, float X, float Padding)
    {
        const float Lo = (A < B ? A : B) - X + Padding;
        const float Hi = (A < B ? B : A) - X - Padding;
        if (Lo > Left) Left = Lo < 0 ? Lo : 0;
        if (Hi < Right) Right = Hi > 0 ? Hi : 0;
    }

    float Clamp(float X) const { return X < Left ? Left : (X > Right ? Right : X); }
};

// The router may omit either pin stub when that leg has zero height.
// Derive both stubs from live pins when drawing, independent of array length.
template<class Points, class Vector>
void Move(Points& P, int Count, int Grip, bool Manual, const Vector& Delta)
{
    if (Manual)
    {
        for (int I = 0; I < Count; ++I) P[I] += Delta;
        return;
    }
    if (Grip < 1 || Grip + 1 >= Count) return;
    P[Grip] += Delta;
    P[Grip-1].Y = P[Grip+1].Y = P[Grip].Y;
}

template<class Vector, class Append>
void Rail(const Vector& Start, const Vector& End, Vector A, const Vector& Grip, Vector B, Append Add)
{
    Add(Vector(A.X, Start.Y));
    A.Y = B.Y = Grip.Y;
    Add(A);
    Add(B);
    Add(Vector(B.X, End.Y));
}
}
