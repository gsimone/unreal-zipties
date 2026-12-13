#include "ZipTies.h"

#include "EdGraphUtilities.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/IInputProcessor.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "SGraphPanel.h"
#include "UObject/Package.h"
#include "UObject/UObjectBase.h"

namespace ZipTies
{
TMap<const SGraphPanel*, TSharedPtr<FView>> Views;
UZipTiesLayout* Layout = nullptr;

void FView::Refresh() const
{
    if (auto P = Panel.Pin())
    {
        P->Invalidate(EInvalidateWidgetReason::Paint);
    }
}

static FString Filename()
{
    return FPaths::ProjectSavedDir() / TEXT("ZipTies") / TEXT("Layout.json");
}
}

void UZipTiesLayout::Load()
{
    FString Json;
    FZipTieBook Loaded;
    if (FFileHelper::LoadFileToString(Json, *ZipTies::Filename()) &&
        FJsonObjectConverter::JsonObjectStringToUStruct(Json, &Loaded))
    {
        Book = MoveTemp(Loaded);
    }
}

void UZipTiesLayout::Save() const
{
    FString Json;
    const FString File = ZipTies::Filename();
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
    if (!FJsonObjectConverter::UStructToJsonObjectString(Book, Json) ||
        !FFileHelper::SaveStringToFile(Json, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        UE_LOG(LogTemp, Warning, TEXT("ZipTies: could not save %s"), *File);
    }
    for (auto& Pair : ZipTies::Views)
    {
        Pair.Value->Refresh();
    }
}

void UZipTiesLayout::PostEditUndo()
{
    Super::PostEditUndo();
    Save();
}

class FZipTiesModule final : public IModuleInterface
{
    TSharedPtr<FGraphPanelPinConnectionFactory> Factory;
    TSharedPtr<IInputProcessor> Input;
    FDelegateHandle PreExitHandle;

public:
    virtual void StartupModule() override
    {
        if (!FSlateApplication::IsInitialized()) return;
        ZipTies::Layout = NewObject<UZipTiesLayout>(GetTransientPackage(), NAME_None, RF_Transactional | RF_Transient);
        ZipTies::Layout->AddToRoot();
        ZipTies::Layout->Load();
        PreExitHandle = FCoreDelegates::OnEnginePreExit.AddRaw(this, &FZipTiesModule::ReleaseResources);
        Factory = ZipTies::MakeFactory();
        Input = ZipTies::MakeInput();
        FEdGraphUtilities::RegisterVisualPinConnectionFactory(Factory);
        FSlateApplication::Get().RegisterInputPreProcessor(Input);
        UE_LOG(LogTemp, Display, TEXT("ZipTies: ready. Ctrl+Alt+Z for commands over a Blueprint graph."));
    }

    virtual void ShutdownModule() override
    {
        FCoreDelegates::OnEnginePreExit.Remove(PreExitHandle);
        ReleaseResources();
    }

private:
    // Normal exit arrives here before Slate and the UObject array shut down.
    // Module unload can happen independently, or after that exit callback.
    void ReleaseResources()
    {
        if (Input && FSlateApplication::IsInitialized())
            FSlateApplication::Get().UnregisterInputPreProcessor(Input);
        if (Factory) FEdGraphUtilities::UnregisterVisualPinConnectionFactory(Factory);
        Input.Reset();
        Factory.Reset();
        ZipTies::Views.Reset();
        UZipTiesLayout* OldLayout = ZipTies::Layout;
        ZipTies::Layout = nullptr;
        if (OldLayout && UObjectInitialized())
            OldLayout->RemoveFromRoot();
    }
};

IMPLEMENT_MODULE(FZipTiesModule, ZipTies)
