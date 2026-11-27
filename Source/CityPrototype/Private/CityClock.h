#pragma once

#include "CoreMinimal.h"

enum class ECitySpeed : uint8 { Paused, Half, Normal, Double, Quadruple, Count };

class FCityClock
{
public:
    static constexpr float AfternoonHour = 14.0f;
    static constexpr float NightHour = 22.0f;
    static constexpr float DayDuration = 360.0f;

    ECitySpeed GetSpeed() const { return Speed; }
    float GetHourOfDay() const { return HourOfDay; }

    void SetHourOfDay(float Hour)
    {
        if (FMath::IsFinite(Hour))
        {
            const float Wrapped = FMath::Fmod(Hour, 24.0f);
            HourOfDay = Wrapped < 0.0f ? Wrapped + 24.0f : Wrapped;
        }
    }

    void AdvanceTimeOfDay(float SimulationSeconds)
    {
        SetHourOfDay(HourOfDay + SimulationSeconds * (24.0f / DayDuration));
    }

    float SunHeight() const
    {
        return FMath::Sin((HourOfDay - 6.0f) * (UE_PI / 12.0f));
    }

    float NightBlend() const
    {
        return 1.0f - FMath::SmoothStep(-0.20f, 0.12f, SunHeight());
    }

    void SetSpeed(ECitySpeed Choice)
    {
        Speed = Choice;
        if (Speed != ECitySpeed::Paused)
        {
            RunningSpeed = Speed;
        }
    }

    void TogglePause()
    {
        SetSpeed(Speed == ECitySpeed::Paused ? RunningSpeed : ECitySpeed::Paused);
    }

    void StepSpeed(int32 Direction)
    {
        SetSpeed(static_cast<ECitySpeed>(FMath::Clamp(static_cast<int32>(RunningSpeed) + Direction,
            static_cast<int32>(ECitySpeed::Half), static_cast<int32>(ECitySpeed::Quadruple))));
    }

    float SimulationSeconds(float FrameSeconds) const
    {
        constexpr float Rates[] = {0.0f, 0.5f, 1.0f, 2.0f, 4.0f};
        static_assert(UE_ARRAY_COUNT(Rates) == static_cast<int32>(ECitySpeed::Count));
        // Bound catch-up after a window or machine stall before applying the selected speed.
        return FMath::Clamp(FrameSeconds, 0.0f, 0.2f) * Rates[static_cast<int32>(Speed)];
    }

private:
    float HourOfDay = AfternoonHour;
    ECitySpeed Speed = ECitySpeed::Normal;
    ECitySpeed RunningSpeed = ECitySpeed::Normal;
};
