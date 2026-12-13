#include "ZipTies.h"

#include "EdGraph/EdGraphNode.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "SGraphPanel.h"
#include "ScopedTransaction.h"
#include "Widgets/Notifications/SNotificationList.h"

namespace ZipTies
{
static void Status(const FString& Text)
{
    UE_LOG(LogTemp, Display, TEXT("ZipTies: %s"), *Text);
    FNotificationInfo Info(FText::FromString(Text));
    Info.ExpireDuration = 2.2f;
    FSlateNotificationManager::Get().AddNotification(Info);
}

static void Commit(const FView& View, FZipTiePage Page, const TCHAR* Description)
{
    if (!Layout || !View.Panel.IsValid()) return;
    const FScopedTransaction Transaction(FText::FromString(Description));
    Layout->Modify(false);
    Layout->Book.Pages.Add(View.Path, MoveTemp(Page));
    Layout->Save();
}

static bool Matches(const FZipTieLine& Line, const Key& Id)
{
    return Key::Read(Line) == Id;
}

static FZipTieLine& Replace(FZipTiePage& Page, const Key& Id)
{
    Page.Lines.RemoveAll([&](const FZipTieLine& L){ return Matches(L, Id); });
    auto& L = Page.Lines.AddDefaulted_GetRef();
    Id.Write(L);
    return L;
}

static void AutoRoute(const FView& View)
{
    const auto Panel = View.Panel.Pin();
    if (!Panel || !Layout) return;
    TSet<FGuid> Selection;
    for (const UEdGraphNode* N : Panel->GetSelectedGraphNodes())
        if (N) Selection.Add(N->NodeGuid);

    FZipTiePage Page = Layout->Book.Pages.FindRef(View.Path);
    std::vector<ZipRouter::Wire> Wires;
    TArray<Key> Keys;
    for (const auto& Pair : View.Wires)
    {
        const FWire& W = Pair.Value;
        if (!Selection.Contains(Pair.Key.Source) || !Selection.Contains(Pair.Key.Target)) continue;
        const int32* S = View.Indices.Find(Pair.Key.Source);
        const int32* T = View.Indices.Find(Pair.Key.Target);
        if (!S || !T || *S == *T) continue;
        if (Page.Lines.ContainsByPredicate([&](const FZipTieLine& L)
            { return L.bManual && Matches(L, Pair.Key); })) continue;
        Keys.Add(Pair.Key);
        Wires.push_back({{W.A.X,W.A.Y}, {W.B.X,W.B.Y}, *S, *T});
    }
    if (Wires.empty())
    {
        Status(TEXT("Select both ends of visible Blueprint wires. Manual ties are pinned."));
        return;
    }
    const auto Result = ZipRouter::Solve(View.Boxes, Wires, 13.f);
    TMap<int32,FGuid> Groups;
    int32 Count = 0;
    int32 Restored = 0;
    for (int32 I=0; I<Keys.Num(); ++I)
    {
        const auto& Route = Result[I];
        if (Route.Points.empty())
        {
            Restored += Page.Lines.RemoveAll([&](const FZipTieLine& L)
            {
                return !L.bManual && Matches(L, Keys[I]);
            });
            continue;
        }
        FZipTieLine& Line = Replace(Page, Keys[I]);
        for (const auto& Pt : Route.Points) Line.Points.Emplace(Pt.X, Pt.Y);
        if (Route.Tie >= 0 && Line.Points.IsValidIndex(Route.Grip))
        {
            FGuid& Id = Groups.FindOrAdd(Route.Tie);
            if (!Id.IsValid()) Id = FGuid::NewGuid();
            Line.Tie = Id;
            Line.Grip = Route.Grip;
        }
        ++Count;
    }
    if (!Count && !Restored)
    {
        Status(TEXT("No route found. Try a selection with more room between nodes."));
        return;
    }
    Commit(View, MoveTemp(Page), TEXT("Route Blueprint zip ties"));
    Status(FString::Printf(TEXT("Zip Ties: %d routed, %d ties, %d direct again"), Count, Groups.Num(), Restored));
}

static bool Crosses(const FWire& W, Vec A, Vec B, Vec& Hit)
{
    const Vec V = B-A;
    Vec P = W.A;
    for (int32 J=1; J<=48; ++J)
    {
        const Vec Q = FMath::CubicInterp(W.A, W.StartTangent, W.B, W.EndTangent, J/48.f);
        const Vec U = Q-P;
        const float D = U ^ V;
        if (FMath::Abs(D)>0.0001f)
        {
            const float T = ((A-P)^V)/D;
            const float S = ((A-P)^U)/D;
            if (T>=0 && T<=1 && S>=0 && S<=1)
            {
                Hit = P + T*U;
                return true;
            }
        }
        P=Q;
    }
    return false;
}

static void Sweep(const FView& V)
{
    FZipTiePage Page=Layout->Book.Pages.FindRef(V.Path);
    TArray<Key> Hits;
    Vec Center=Vec::ZeroVector;
    float Left=-1.e9f, Right=1.e9f;
    for (const auto& Pair : V.Wires)
    {
        if (Page.Lines.ContainsByPredicate([&](const FZipTieLine& Line){return Matches(Line,Pair.Key);}))
            continue;
        const FWire& W=Pair.Value;
        Vec Hit;
        if (W.B.X-W.A.X<42 || !Crosses(W,V.Down,V.Cursor,Hit)) continue;
        Hits.Add(Pair.Key);
        Center+=Hit;
        Left=FMath::Max(Left,W.A.X+10.f);
        Right=FMath::Min(Right,W.B.X-10.f);
    }
    if (Hits.Num()<2 || Right-Left<22)
    {
        Status(TEXT("Sweep across two or more untied, forward wires in a common gap."));
        return;
    }
    Center/=static_cast<float>(Hits.Num());
    const float Half=FMath::Min(100.f,(Right-Left)*0.27f);
    Center.X=FMath::Clamp(Center.X,Left+Half,Right-Half);
    Hits.Sort([&](const Key& A, const Key& B)
    {
        const FWire& L=V.Wires.FindChecked(A);
        const FWire& R=V.Wires.FindChecked(B);
        return L.A.Y==R.A.Y ? L.B.Y<R.B.Y : L.A.Y<R.A.Y;
    });
    const FGuid Id=FGuid::NewGuid();
    for (int32 I=0; I<Hits.Num(); ++I)
    {
        FZipTieLine& L=Replace(Page,Hits[I]);
        const float Y=Center.Y+(I-(Hits.Num()-1)*0.5f)*13.f;
        L.Points.Emplace(Center.X-Half,Y);
        L.Points.Emplace(Center.X+Half,Y);
        L.Grip=0;
        L.bManual=true;
        L.Tie=Id;
    }
    Commit(V,MoveTemp(Page),TEXT("Tie Blueprint wires"));
    Status(FString::Printf(TEXT("Tied %d wires. Drag either mint band."), Hits.Num()));
}

static void Clear(const FView& View)
{
    if (Layout->Book.Pages.Contains(View.Path))
        Commit(View,FZipTiePage(),TEXT("Clear Blueprint zip ties"));
}

static void ShowMenu(FSlateApplication& App, const TSharedPtr<FView>& V)
{
    FMenuBuilder Menu(true,nullptr);
    auto Add=[&](const TCHAR* Label, const TCHAR* Tip, TFunction<void()> Action)
    {
        Menu.AddMenuEntry(FText::FromString(Label),FText::FromString(Tip),FSlateIcon(),
            FUIAction(FExecuteAction::CreateLambda([Action](){ if (Layout) Action(); })));
    };
    Menu.BeginSection(TEXT("ZipTies"),FText::FromString(TEXT("Zip Ties  /  Ctrl+Alt+drag to sweep")));
    Add(TEXT("Do the Magic for Me"),TEXT("Route selected nodes (Ctrl+Alt+T)"),[V](){AutoRoute(*V);});
    Add(TEXT("Clear Zip Ties"),TEXT("Return this graph to native wires"),[V](){Clear(*V);});
    Menu.EndSection();
    Menu.BeginSection(TEXT("Corners"),FText::FromString(TEXT("Elbow roundness")));
    auto Bend=[&](const TCHAR* Label, float Radius)
    {
        Add(Label,TEXT("Reshape this graph's bends without moving ties"),[V,Radius]()
        {
            FZipTiePage Page=Layout->Book.Pages.FindRef(V->Path);
            Page.Radius=Radius;
            Commit(*V,MoveTemp(Page),TEXT("Change zip tie roundness"));
        });
    };
    Bend(TEXT("Square"),0.f);
    Bend(TEXT("Medium"),26.f);
    Bend(TEXT("Soft"),96.f);
    Menu.EndSection();
    if (auto Panel=V->Panel.Pin())
        App.PushMenu(Panel.ToSharedRef(),FWidgetPath(),Menu.MakeWidget(),App.GetCursorPos(),
            FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
}

class FInput final : public IInputProcessor
{
    TSharedPtr<FView> Active;

    static TSharedPtr<FView> UnderMouse(FSlateApplication& App)
    {
        const FWidgetPath Path=App.LocateWindowUnderMouse(App.GetCursorPos(),App.GetInteractiveTopLevelWindows());
        for (int32 I=Path.Widgets.Num()-1; I>=0; --I)
        {
            const SWidget* Widget=&Path.Widgets[I].Widget.Get();
            for (const auto& Pair : Views)
            {
                if (Pair.Key==Widget && Pair.Value->Panel.IsValid() && Pair.Key->IsGraphEditable())
                    return Pair.Value;
            }
        }
        return nullptr;
    }

    static Vec GraphPoint(const FView& V, const FPointerEvent& E)
    {
        const auto Panel=V.Panel.Pin();
        if (!Panel) return V.Down;
        const Vec Local=Panel->GetTickSpaceGeometry().AbsoluteToLocal(E.GetScreenSpacePosition());
        return Panel->PanelCoordToGraphCoord(Local);
    }

    void Cancel()
    {
        if (!Active) return;
        Active->bSweeping=false;
        Active->Moving.Invalidate();
        Active->Refresh();
        Active.Reset();
    }

public:
    virtual const TCHAR* GetDebugName() const override { return TEXT("Blueprint Zip Ties"); }

    virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override
    {
        if (Active && !Active->Panel.IsValid()) Cancel();
        for (auto It=Views.CreateIterator(); It; ++It)
            if (!It.Value()->Panel.IsValid()) It.RemoveCurrent();
    }

    virtual bool HandleKeyDownEvent(FSlateApplication& App,const FKeyEvent& E) override
    {
        if (Active && E.GetKey()==EKeys::Escape) { Cancel(); return true; }
        if (!E.IsControlDown() || !E.IsAltDown() || E.IsRepeat() || Active) return false;
        if (E.GetKey()!=EKeys::Z && E.GetKey()!=EKeys::T && E.GetKey()!=EKeys::BackSpace) return false;
        auto V=UnderMouse(App);
        if (!V) return false;
        if (E.GetKey()==EKeys::Z) ShowMenu(App,V);
        else if (E.GetKey()==EKeys::T) AutoRoute(*V);
        else Clear(*V);
        return true;
    }

    virtual bool HandleMouseButtonDownEvent(FSlateApplication& App,const FPointerEvent& E) override
    {
        if (Active) { Cancel(); return true; }
        if (E.GetEffectingButton()!=EKeys::LeftMouseButton) return false;
        auto V=UnderMouse(App);
        if (!V) return false;
        V->Down=V->Cursor=GraphPoint(*V,E);
        if (E.IsControlDown() && E.IsAltDown())
            V->bSweeping=true;
        else
        {
            const float Hit=8.f/FMath::Max(.1f,V->Panel.Pin()->GetZoomAmount());
            for (const auto& Bar : V->Bands)
            {
                const Vec D=Bar.B-Bar.A;
                const float T=FMath::Clamp(((V->Down-Bar.A)|D)/FMath::Max(D.SizeSquared(),.001f),0.f,1.f);
                if ((V->Down-Bar.A-T*D).SizeSquared()<=Hit*Hit) { V->Moving=Bar.Id; break; }
            }
        }
        if (!V->bSweeping && !V->Moving.IsValid()) return false;
        V->Slide = ZipDrag::Bounds{};
        if (V->Moving.IsValid())
        {
            if (const FZipTiePage* Page = Layout->Book.Pages.Find(V->Path))
            {
                for (const auto& Line : Page->Lines)
                {
                    if (Line.Tie != V->Moving) continue;
                    if (Line.bManual && Line.Points.Num() == 2)
                    {
                        if (const FWire* Wire = V->Wires.Find(Key::Read(Line)))
                            V->Slide.Limit(Wire->A.X, Wire->B.X - float(Line.Points[1].X-Line.Points[0].X),
                                           float(Line.Points[0].X), 10.f);
                    }
                    else if (Line.Grip > 0 && Line.Points.IsValidIndex(Line.Grip+1))
                    {
                        const int32 I = Line.Grip;
                        V->Slide.Limit(float(Line.Points[I-1].X), float(Line.Points[I+1].X),
                                       float(Line.Points[I].X), Page->Radius + 4.f);
                    }
                }
            }
        }
        Active=V;
        return true;
    }

    virtual bool HandleMouseMoveEvent(FSlateApplication&,const FPointerEvent& E) override
    {
        if (!Active) return false;
        if (!E.IsMouseButtonDown(EKeys::LeftMouseButton)) { Cancel(); return false; }
        Active->Cursor=GraphPoint(*Active,E);
        Active->Refresh();
        return true;
    }

    virtual bool HandleMouseButtonUpEvent(FSlateApplication&,const FPointerEvent& E) override
    {
        if (!Active || E.GetEffectingButton()!=EKeys::LeftMouseButton) return false;
        Active->Cursor=GraphPoint(*Active,E);
        if (Active->bSweeping) Sweep(*Active);
        else
        {
            const FVector2D Delta(Active->Delta());
            if (Delta.SizeSquared()>1.)
            {
                FZipTiePage Page=Layout->Book.Pages.FindRef(Active->Path);
                for (auto& L : Page.Lines)
                    if (L.Tie==Active->Moving)
                        ZipDrag::Move(L.Points, L.Points.Num(), L.Grip, L.bManual, Delta);
                Commit(*Active,MoveTemp(Page),TEXT("Move zip tie"));
            }
        }
        Cancel();
        return true;
    }
};

TSharedPtr<IInputProcessor> MakeInput()
{
    return MakeShared<FInput>();
}
}
