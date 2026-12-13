#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ZipTiesLayout.generated.h"

// Layout is keyed by graph path and pin GUIDs, never by live widget pointers.
USTRUCT()
struct FZipTieLine
{
    GENERATED_BODY()

    UPROPERTY() FGuid SourceNode;
    UPROPERTY() FGuid TargetNode;
    UPROPERTY() FGuid Output;
    UPROPERTY() FGuid Input;
    UPROPERTY() TArray<FVector2D> Points;
    UPROPERTY() FGuid Tie;
    UPROPERTY() int32 Grip = INDEX_NONE;
    UPROPERTY() bool bManual = false;
};

USTRUCT()
struct FZipTiePage
{
    GENERATED_BODY()

    UPROPERTY() TArray<FZipTieLine> Lines;
    UPROPERTY() float Radius = 26.f;
};

USTRUCT()
struct FZipTieBook
{
    GENERATED_BODY()

    UPROPERTY() TMap<FString, FZipTiePage> Pages;
};

// A transient undo target keeps layout edits out of the Blueprint transaction.
UCLASS(Transient)
class UZipTiesLayout : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY() FZipTieBook Book;

    void Load();
    void Save() const;
    virtual void PostEditUndo() override;
};
