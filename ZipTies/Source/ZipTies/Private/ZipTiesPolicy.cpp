#include "ZipTies.h"

#include "BlueprintConnectionDrawingPolicy.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphUtilities.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElementTypes.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "SGraphPin.h"

namespace ZipTies
{
static Key Identify(const UEdGraphPin& From, const UEdGraphPin& To)
{
    return {From.GetOwningNode()->NodeGuid, From.PinId, To.GetOwningNode()->NodeGuid, To.PinId};
}

// Older saved layouts lack owners. Check the entire graph, including culled
// nodes, before migrating a link. Never guess when multiple copies exist.
static void UpgradeLegacyPage(const UEdGraph& Graph, FZipTiePage& Page)
{
    auto Legacy = [](const FZipTieLine& L) { return !L.SourceNode.IsValid() || !L.TargetNode.IsValid(); };
    if (!Page.Lines.ContainsByPredicate(Legacy)) return;
    using PinPair = TPair<FGuid, FGuid>;
    TMap<PinPair, Key> First;
    TSet<PinPair> Ambiguous;
    for (const UEdGraphNode* Node : Graph.Nodes)
    {
        if (!Node) continue;
        for (const UEdGraphPin* From : Node->Pins)
        {
            if (!From || From->Direction != EGPD_Output) continue;
            for (const UEdGraphPin* To : From->LinkedTo)
            {
                if (!To || !To->GetOwningNodeUnchecked()) continue;
                const PinPair Pins(From->PinId, To->PinId);
                if (First.Contains(Pins)) Ambiguous.Add(Pins);
                else First.Add(Pins, Identify(*From, *To));
            }
        }
    }
    for (auto& Line : Page.Lines)
    {
        if (!Legacy(Line)) continue;
        const PinPair Pins(Line.Output, Line.Input);
        if (!Ambiguous.Contains(Pins))
            if (const Key* Unique = First.Find(Pins)) Unique->Write(Line);
    }
    Page.Lines.RemoveAll(Legacy);
}

class FPolicy final : public FKismetConnectionDrawingPolicy
{
    TSharedPtr<FView> View;
    Vec Origin = Vec::ZeroVector;
    float Radius = 0;
    TMap<Key, const FZipTieLine*> Routes;
    TMap<FGuid, TArray<Vec>> Grips;
    TMap<FGuid, TArray<Vec>> Ends;

    Vec Pixel(Vec P) const { return Origin + P * ZoomFactor; }

    void Stroke(Vec A, Vec B, float Thickness, FLinearColor Color) const
    {
        const Vec D = B - A;
        FSlateDrawElement::MakeDrawSpaceSpline(DrawElementsList, WireLayerID + 1,
            A, D, B, D, Thickness, ESlateDrawEffect::None, Color);
    }

    void Band(FGuid Id, TArray<Vec>& Points)
    {
        if (Points.Num() < 2) return;
        Vec Lo = Points[0], Hi = Points[0];
        for (Vec P : Points)
        {
            Lo.X = FMath::Min(Lo.X, P.X);
            Lo.Y = FMath::Min(Lo.Y, P.Y);
            Hi.X = FMath::Max(Hi.X, P.X);
            Hi.Y = FMath::Max(Hi.Y, P.Y);
        }
        const bool Vertical = Hi.Y - Lo.Y > Hi.X - Lo.X;
        const Vec Along = Vertical ? Vec(0,1) : Vec(1,0);
        const Vec Across(Along.Y, -Along.X);
        const float Half = 0.5f * ((Hi - Lo) | Along) + 6.f;
        const Vec Center = (Lo + Hi) * 0.5f;
        const Vec A = Center - Half * Along;
        const Vec B = Center + Half * Along;
        View->Bands.Add(FBand{Id, A, B});
        const float U = FMath::Clamp(ZoomFactor, 0.65f, 1.8f);
        const FLinearColor Dark(0.007f, 0.024f, 0.022f, 1);
        const FLinearColor Mint = Id == View->Moving ? FLinearColor::White : FLinearColor(0.075f,0.98f,0.58f,1);
        Stroke(Pixel(A), Pixel(B), U * 9, Dark);
        Stroke(Pixel(A), Pixel(B), U * 5, Mint);
        const Vec P = Pixel(A);
        Stroke(P - Across * (U*7), P + Across * (U*7), U*10, Dark);
        Stroke(P - Across * (U*5), P + Across * (U*5), U*6, Mint);
        Stroke(P - Across * (U*2), P + Across * (U*2), U*2, Dark);
    }

    // Each piece goes through the Kismet drawing policy, including the engine's
    // hit testing, wire colors, execution traces, and slice interaction.
    void DrawRoute(int32 Layer, const FConnectionParams& Params, const TArray<Vec>& Path, bool Manual, float RailTrim)
    {
        auto Piece = [&](Vec A, Vec B, Vec TangentA, Vec TangentB)
        {
            if ((B-A).SizeSquared() < 0.01f) return;
            FConnectionParams Style = Params;
            Style.StartTangent = TangentA;
            Style.EndTangent = TangentB;
            FKismetConnectionDrawingPolicy::DrawConnection(Layer, A, B, Style);
        };
        if (Manual && Path.Num() == 4 && Radius > 0.f)
        {
            // Smooth fan-in and fan-out tangent to the pins and straight rail.
            auto Lead = [&](Vec A, Vec B)
            {
                const Vec H(FMath::Max(1.f, FMath::Abs(B.X-A.X)*1.18f), 0.f);
                Piece(A, B, H, H);
            };
            Lead(Path[0], Path[1]);
            const Vec D = Path[2]-Path[1];
            Piece(Path[1], Path[2], D, D);
            Lead(Path[2], Path[3]);
            return;
        }
        Vec Last = Path[0];
        for (int32 I = 1; I + 1 < Path.Num(); ++I)
        {
            const Vec P = Path[I], In = P - Path[I-1], Out = Path[I+1] - P;
            float Trim = FMath::Min(Radius * ZoomFactor, 0.44f * FMath::Min(In.Size(), Out.Size()));
            if (I == 2 || I == 3) Trim = FMath::Min(Trim, RailTrim);
            const Vec A = P - In.GetSafeNormal() * Trim;
            const Vec B = P + Out.GetSafeNormal() * Trim;
            Piece(Last, A, A-Last, A-Last);
            Piece(A, B, (P-A)*1.66f, (B-P)*1.66f);
            Last = B;
        }
        Piece(Last, Path.Last(), Path.Last()-Last, Path.Last()-Last);
    }

public:
    using FKismetConnectionDrawingPolicy::FKismetConnectionDrawingPolicy;
    using FKismetConnectionDrawingPolicy::DrawConnection;

    virtual void Draw(TMap<TSharedRef<SWidget>, FArrangedWidget>& Pins, FArrangedChildren& Nodes) override
    {
        if (!Layout || Nodes.Num() == 0 || ZoomFactor <= 0.f)
        {
            FKismetConnectionDrawingPolicy::Draw(Pins, Nodes);
            return;
        }
        // At this point SGraphPanel has added synthetic geometries for culled nodes.
        const TSharedPtr<SGraphPanel> Panel = StaticCastSharedRef<SGraphNode>(Nodes[0].Widget)->GetOwnerPanel();
        if (!Panel.IsValid())
        {
            FKismetConnectionDrawingPolicy::Draw(Pins, Nodes);
            return;
        }
        auto& Slot = Views.FindOrAdd(Panel.Get());
        if (!Slot || Slot->Panel.Pin() != Panel || Slot->Path != GraphObj->GetPathName())
        {
            Slot = MakeShared<FView>();
            Slot->Panel = Panel;
            Slot->Path = GraphObj->GetPathName();
        }
        View = Slot;
        View->Wires.Reset();
        View->Boxes.clear();
        View->Indices.Reset();
        View->Bands.Reset();
        const Vec Offset = Panel->GetViewOffset();
        Origin = Panel->GetPaintSpaceGeometry().LocalToAbsolute(-Offset * Panel->GetZoomAmount());
        if (auto* Page = Layout->Book.Pages.Find(View->Path))
        {
            UpgradeLegacyPage(*GraphObj, *Page);
            Radius = FMath::Clamp(Page->Radius, 0.f, 160.f);
            for (const FZipTieLine& Route : Page->Lines)
                Routes.Add(Key::Read(Route), &Route);
        }
        for (int32 I = 0; I < Nodes.Num(); ++I)
        {
            const auto Visual = StaticCastSharedRef<SGraphNode>(Nodes[I].Widget);
            const UEdGraphNode* Node = Visual->GetNodeObj();
            if (!Node || Node->IsA<UEdGraphNode_Comment>()) continue;
            const Vec P = Visual->GetPosition2f();
            const Vec Size = Visual->GetDesiredSize();
            View->Indices.Add(Node->NodeGuid, static_cast<int32>(View->Boxes.size()));
            View->Boxes.push_back({P.X,P.Y,P.X+Size.X,P.Y+Size.Y});
        }

        FKismetConnectionDrawingPolicy::Draw(Pins, Nodes);
        for (auto& Pair : Grips) Band(Pair.Key, Pair.Value);
        for (auto& Pair : Ends) Band(Pair.Key, Pair.Value);
        if (View->bSweeping)
            Stroke(Pixel(View->Down), Pixel(View->Cursor), 3.f, FLinearColor(0.08f,1.f,0.59f,1.f));
    }

    virtual bool IsConnectionCulled(const FArrangedWidget& StartLink, const FArrangedWidget& EndLink) const override
    {
        if (!FKismetConnectionDrawingPolicy::IsConnectionCulled(StartLink, EndLink)) return false;
        if (Routes.IsEmpty()) return true;
        // Keep native culling for all unrelated links, including duplicates.
        const auto* A = StaticCastSharedRef<SGraphPin>(StartLink.Widget)->GetPinObj();
        const auto* B = StaticCastSharedRef<SGraphPin>(EndLink.Widget)->GetPinObj();
        return !A || !B || !A->GetOwningNodeUnchecked() || !B->GetOwningNodeUnchecked() ||
               !Routes.Contains(Identify(*A, *B));
    }

    virtual void DrawConnection(int32 Layer, const Vec& Start, const Vec& End, const FConnectionParams& Params) override
    {
        const UEdGraphPin* From = Params.AssociatedPin1;
        const UEdGraphPin* To = Params.AssociatedPin2;
        if (!View || !From || !To || !From->GetOwningNodeUnchecked() || !To->GetOwningNodeUnchecked())
        {
            FKismetConnectionDrawingPolicy::DrawConnection(Layer, Start, End, Params);
            return;
        }
        const Key Id = Identify(*From, *To);
        const Vec T = ComputeSplineTangent(Start, End) / ZoomFactor;
        View->Wires.Add(Id, FWire{
            (Start-Origin)/ZoomFactor, (End-Origin)/ZoomFactor,
            Params.StartDirection == EGPD_Output ? T : -T,
            Params.EndDirection == EGPD_Input ? T : -T});
        const FZipTieLine* Line = Routes.FindRef(Id);
        if (!Line || Line->Points.IsEmpty())
        {
            FKismetConnectionDrawingPolicy::DrawConnection(Layer, Start, End, Params);
            return;
        }
        TArray<Vec> Path;
        Path.Reserve(Line->Points.Num()+2);
        Path.Add(Start);
        float RailTrim = 1.e9f;
        if (Line->Tie.IsValid() && Line->Grip >= 0 && Line->Points.IsValidIndex(Line->Grip))
        {
            // Preview and commit use identical data. The grip is a handle on
            // the rail, never an extra vertex in the curve.
            TArray<FVector2D, TInlineAllocator<5>> Points;
            Points.Append(Line->Points);
            const FVector2D Delta(View->Moving == Line->Tie ? View->Delta() : Vec::ZeroVector);
            ZipDrag::Move(Points,Points.Num(),Line->Grip,Line->bManual,Delta);
            if (Line->bManual && Points.Num() == 2)
            {
                Grips.FindOrAdd(Line->Tie).Add(Vec(Points[0]));
                Ends.FindOrAdd(Line->Tie).Add(Vec(Points[1]));
                Path.Add(Pixel(Vec(Points[0])));
                Path.Add(Pixel(Vec(Points[1])));
            }
            else if (Line->Grip > 0 && Points.IsValidIndex(Line->Grip+1))
            {
                const Vec A = Pixel(Vec(Points[Line->Grip-1]));
                const Vec B = Pixel(Vec(Points[Line->Grip+1]));
                const Vec Grip(Points[Line->Grip]);
                Grips.FindOrAdd(Line->Tie).Add(Grip);
                const Vec G = Pixel(Grip);
                RailTrim = FMath::Max(0.f, FMath::Min(FMath::Abs(A.X-G.X), FMath::Abs(B.X-G.X)) - 3.f*ZoomFactor);
                ZipDrag::Rail(Start,End,A,G,B,[&](Vec P){Path.Add(P);});
            }
        }
        else
        {
            for (const auto& P : Line->Points) Path.Add(Pixel(Vec(P)));
        }
        Path.Add(End);
        const int32 EarlierSlices = ConnectionsIntersectingSliceLine.Num();
        const float PreviousDistance = SplineOverlapResult.GetDistanceSquared();
        DrawRoute(Layer, Params, Path, Line->bManual, RailTrim);

        // Every visible piece represents the same pair of pins. Crossing two
        // legs in one slice must not break a Blueprint connection twice.
        if (ConnectionsIntersectingSliceLine.Num() > EarlierSlices + 1)
            ConnectionsIntersectingSliceLine.SetNum(EarlierSlices + 1, EAllowShrinking::No);
        // Control-drag chooses the closer real pin, not the closer elbow.
        const float Distance = SplineOverlapResult.GetDistanceSquared();
        if (Distance < PreviousDistance)
        {
            SplineOverlapResult = FGraphSplineOverlapResult(
                Params.AssociatedPin1, Params.AssociatedPin2, Distance,
                (AbsoluteMousePosition - Start).SizeSquared(),
                (AbsoluteMousePosition - End).SizeSquared(), true);
        }
    }
};

class FFactory final : public FGraphPanelPinConnectionFactory
{
public:
    virtual FConnectionDrawingPolicy* CreateConnectionPolicy(const UEdGraphSchema* Schema,
        int32 BackLayer, int32 FrontLayer, float Zoom, const FSlateRect& Clip,
        FSlateWindowElementList& Elements, UEdGraph* Graph) const override
    {
        if (!Graph || !Schema || Schema->GetClass() != UEdGraphSchema_K2::StaticClass()) return nullptr;
        return new FPolicy(BackLayer, FrontLayer, Zoom, Clip, Elements, Graph);
    }
};

TSharedPtr<FGraphPanelPinConnectionFactory> MakeFactory()
{
    return MakeShared<FFactory>();
}
}
