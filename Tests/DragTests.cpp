#include "../ZipTies/Source/ZipTies/Private/ZipDrag.h"
#include <cassert>
#include <vector>
#include <cmath>
#include <cstdio>

struct P
{
    float X, Y;
    P(float InX, float InY) : X(InX), Y(InY) {}
    P& operator+=(const P& D) { X+=D.X; Y+=D.Y; return *this; }
};

int main()
{
    // Strategy Touch Controls, primary fan. Coordinates relative to lane 0.
    const int Right[]={427,321,551,347,375,1370,333};
    const int From[]={-304,-272,-240,-208,-208,-208,-176};
    const int To[]={288,-432,-126,-400,320,358,430};
    ZipDrag::Bounds Range;
    for (int i=0; i<7; ++i) Range.Limit(25.f-13*i,float(Right[i]),179,99);
    for (int dx : {-480,-14,0,12,560})
    for (int dy=-188; dy<=188; ++dy)
    for (int i=0; i<7; ++i)
    {
        const float A=25.f-13*i, B=float(Right[i]), Y=13.f*i;
        P Start(-120,float(From[i])), End(B+110,float(To[i]));
        P Points[]={P(A,Start.Y),P(A,Y),P(179,Y),P(B,Y),P(B,End.Y)};
        P Delta(Range.Clamp(float(dx)),float(dy));
        ZipDrag::Move(Points,5,2,false,Delta);
        assert(Points[1].Y==Y+dy && Points[3].Y==Y+dy);
        assert(Points[0].Y==Start.Y && Points[4].Y==End.Y);
        assert(Points[2].X>=A+99 && Points[2].X<=B-99);
        std::vector<P> Draw;
        ZipDrag::Rail(Start,End,Points[1],Points[2],Points[3],[&](P Q){ Draw.push_back(Q); });
        assert(Draw[1].Y==Draw[2].Y && Draw[0].X==Draw[1].X && Draw[2].X==Draw[3].X);
    }
    // Both legs were omitted by the router. Also accept old saved humps.
    P Flat[]={P(100,0),P(200,-75),P(300,0)};
    std::vector<P> Draw;
    ZipDrag::Rail(P(0,0),P(400,0),Flat[0],Flat[1],Flat[2],[&](P Q){Draw.push_back(Q);});
    assert(Draw[0].Y==0 && Draw[1].Y==-75 && Draw[2].Y==-75 && Draw[3].Y==0);
    ZipDrag::Move(Flat,3,1,false,P(0,15));
    assert(Flat[0].Y==-60 && Flat[2].Y==-60);
    P Manual[]={P(80,70),P(180,70)};
    ZipDrag::Move(Manual,2,0,true,P(-27,29));
    assert(Manual[1].X-Manual[0].X==100 && Manual[0].Y==99 && Manual[1].Y==99);
    ZipDrag::Bounds Reverse;
    Reverse.Limit(101,98,100,15);
    assert(Reverse.Clamp(0)==0 && Reverse.Clamp(100)==0);
    puts("PASS: 13195 Strategy rail positions, alignment, reverse, legacy and manual drag.");
}
