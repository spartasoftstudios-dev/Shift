#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CityBoard.h"
#include "CityPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "UnrealClient.h"

#if CSV_PROFILER
namespace
{
constexpr int32 Warmup = 64;
constexpr int32 CaptureFrames = 192;

struct FCameraPass
{
    const TCHAR* Name;
    int32 FogPixelSize;
    int32 FogSlices;
    bool bFog;
    bool bDistanceFieldShadows;
};

constexpr FCameraPass Passes[] = {
    {TEXT("Baseline1"), 8, 128, true, true},
    {TEXT("FogGrid1"), 16, 64, true, true},
    {TEXT("FogOff"), 8, 128, false, true},
    {TEXT("DistanceFieldShadowsOff"), 8, 128, true, false},
    {TEXT("FogGrid2"), 16, 64, true, true},
    {TEXT("Baseline2"), 8, 128, true, true}
};

class FRunCameraPass : public IAutomationLatentCommand
{
public:
    FRunCameraPass(ACameraActor* InCamera, FString InFolder, FCameraPass InPass, FAutomationTestBase* InTest)
        : Camera(InCamera), Folder(MoveTemp(InFolder)), Pass(InPass), Test(InTest)
    {
    }

    bool Update() override
    {
        if (LastFrame == GFrameCounter) return false;
        LastFrame = GFrameCounter;
        auto* View = Camera.Get();
        if (!View) return true;
        if (Frame == 0)
        {
            Set(TEXT("r.VolumetricFog"), Pass.bFog);
            Set(TEXT("r.VolumetricFog.GridPixelSize"), Pass.FogPixelSize);
            Set(TEXT("r.VolumetricFog.GridSizeZ"), Pass.FogSlices);
            Set(TEXT("r.DistanceFieldShadowing"), Pass.bDistanceFieldShadows);
        }
        if (Frame < Warmup + CaptureFrames)
        {
            const double Phase = 2.0 * UE_PI * double(Frame - Warmup) / CaptureFrames;
            const double Width = 16300.0 + 4200.0 * FMath::Cos(Phase);
            const FRotator Angle(-39.0 + 6.0 * FMath::Sin(Phase), 32.0 + 48.0 * FMath::Sin(Phase), 0);
            const FVector Focus = FCityGrid::Center({15, 34}) + FVector(1100.0 * FMath::Sin(Phase), 900.0 * (FMath::Cos(Phase) - 1), 0);
            View->SetActorLocationAndRotation(Focus - Angle.Vector() * FMath::Max(8000.0, Width * .82), Angle);
            View->GetCameraComponent()->SetOrthoWidth(Width);
            if (Frame == Warmup)
            {
                FCsvProfiler::Get()->BeginCapture(CaptureFrames, Folder, FString(Pass.Name) + TEXT(".csv"));
            }
        }
        else if (Frame >= Warmup + CaptureFrames + 8 && !FCsvProfiler::IsCapturing() && !FCsvProfiler::Get()->IsWritingFile())
        {
            if (!bScreenshotRequested)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(Pass.Name) + TEXT(".png")), false, false);
                bScreenshotRequested = true;
                return false;
            }
            if (FScreenshotRequest::IsScreenshotRequested()) return false;
            Test->TestTrue(Pass.Name, FPaths::FileExists(FPaths::Combine(Folder, FString(Pass.Name) + TEXT(".csv"))));
            return true;
        }
        ++Frame;
        return false;
    }

private:
    static void Set(const TCHAR* Name, int32 Value)
    {
        if (auto* Variable = IConsoleManager::Get().FindConsoleVariable(Name))
            Variable->Set(Value, ECVF_SetByCode);
    }

    TWeakObjectPtr<ACameraActor> Camera;
    FString Folder;
    FCameraPass Pass;
    FAutomationTestBase* Test;
    uint64 LastFrame = MAX_uint64;
    int32 Frame = 0;
    bool bScreenshotRequested = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCityCameraPerf, "CityPrototype.UI.CameraPerf",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)

bool FCityCameraPerf::RunTest(const FString&)
{
    UWorld* World = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    auto* Controller = World ? Cast<ACityController>(World->GetFirstPlayerController()) : nullptr;
    auto* Camera = Controller ? Cast<ACameraActor>(Controller->GetViewTarget()) : nullptr;
    auto* Board = Controller ? Controller->GetBoard() : nullptr;
    FString Folder;
    if (!TestTrue(TEXT("The wide camera route starts from the reserve village"), Camera && Board && Board->GetGrid().GetMonth() == 7)
        || !FParse::Value(FCommandLine::Get(), TEXT("CityPerfFolder="), Folder)) return false;
    Board->GetClock().SetSpeed(ECitySpeed::Paused);
    Board->GetClock().SetHourOfDay(18.1f);
    Controller->SetActorTickEnabled(false);
    for (const FCameraPass& Pass : Passes)
        ADD_LATENT_AUTOMATION_COMMAND(FRunCameraPass(Camera, Folder, Pass, this));
    return true;
}
#endif
#endif
