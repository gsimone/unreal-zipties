#pragma once

#include "CoreMinimal.h"
#include "ZipTiesLayout.h"
#include "ZipRouter.h"
#include "ZipDrag.h"

class SGraphPanel;
struct FGraphPanelPinConnectionFactory;
class IInputProcessor;

namespace ZipTies
{
using Vec = FVector2f;
// Pin GUIDs survive node duplication. Match the owner as well, as Slate's
// FGraphPinHandle does. The page already scopes this key to a single graph.
struct Key
{
    FGuid Source, Output, Target, Input;

    bool operator==(const Key& Other) const
    {
        return Source == Other.Source && Output == Other.Output &&
               Target == Other.Target && Input == Other.Input;
    }

    friend uint32 GetTypeHash(const Key& Id)
    {
        return HashCombine(HashCombine(GetTypeHash(Id.Source), GetTypeHash(Id.Output)),
                           HashCombine(GetTypeHash(Id.Target), GetTypeHash(Id.Input)));
    }

    static Key Read(const FZipTieLine& Line)
    {
        return {Line.SourceNode, Line.Output, Line.TargetNode, Line.Input};
    }

    void Write(FZipTieLine& Line) const
    {
        Line.SourceNode = Source;
        Line.Output = Output;
        Line.TargetNode = Target;
        Line.Input = Input;
    }
};

struct FWire
{
    Vec A, B, StartTangent, EndTangent;
};

struct FBand
{
    FGuid Id;
    Vec A, B;
};

// Rebuilt on each Slate paint. Do not keep EdGraphPin pointers across compiles.
struct FView
{
    TWeakPtr<SGraphPanel> Panel;
    FString Path;
    TMap<Key, FWire> Wires;
    TMap<FGuid, int32> Indices;
    std::vector<ZipRouter::Box> Boxes;
    TArray<FBand> Bands;
    Vec Down = Vec::ZeroVector;
    Vec Cursor = Vec::ZeroVector;
    FGuid Moving;
    ZipDrag::Bounds Slide;
    Vec Delta() const { return Vec(Slide.Clamp(Cursor.X-Down.X), Cursor.Y-Down.Y); }
    bool bSweeping = false;

    void Refresh() const;
};

extern TMap<const SGraphPanel*, TSharedPtr<FView>> Views;
extern UZipTiesLayout* Layout;

TSharedPtr<FGraphPanelPinConnectionFactory> MakeFactory();
TSharedPtr<IInputProcessor> MakeInput();
}
