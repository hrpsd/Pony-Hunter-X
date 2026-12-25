// Copyright Sylvain Michel René Nowé 2026

#include "PonySounds.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"

namespace
{
	constexpr int32 SampleRate = 44100;

	/** Small, fast noise source; each sound gets its own so they stay the same from one play to the next. */
	struct FNoise
	{
		uint32 State;
		explicit FNoise(uint32 Seed) : State(Seed * 747796405u + 2891336453u) {}
		float Next()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return static_cast<float>(State & 0xffffff) / static_cast<float>(0x800000) - 1.f;
		}
	};

	/** A mono buffer being written, in seconds and -1..1 samples. */
	struct FTrack
	{
		TArray<float> Samples;
		explicit FTrack(float Seconds) { Samples.SetNumZeroed(FMath::CeilToInt32(Seconds * SampleRate)); }

		int32 Index(float Seconds) const { return FMath::Clamp(FMath::RoundToInt32(Seconds * SampleRate), 0, Samples.Num()); }

		/** A sine whose pitch slides from FromHz to ToHz, fading out exponentially (Decay per second). */
		void Tone(float Start, float Length, float FromHz, float ToHz, float Gain, float Decay, float Attack = 0.003f, float Square = 0.f)
		{
			double Phase = 0.0;
			const int32 First = Index(Start);
			const int32 Last = Index(Start + Length);
			for (int32 I = First; I < Last; ++I)
			{
				const float T = static_cast<float>(I - First) / SampleRate;
				const float Hz = FMath::Lerp(FromHz, ToHz, T / Length);
				Phase += Hz / SampleRate;
				float Wave = FMath::Sin(static_cast<float>(Phase * UE_TWO_PI));
				// Some odd harmonics for a reedier, more game-like tone.
				Wave += Square * (FMath::Sin(static_cast<float>(Phase * 3.0 * UE_TWO_PI)) / 3.f + FMath::Sin(static_cast<float>(Phase * 5.0 * UE_TWO_PI)) / 5.f);
				const float Envelope = FMath::Min(1.f, T / Attack) * FMath::Exp(-Decay * T) * FMath::Clamp((Length - T) / 0.004f, 0.f, 1.f);
				Samples[I] += Wave * Envelope * Gain;
			}
		}

		/** Noise through a one-pole low-pass (Smooth near 0: dull, near 1: bright), fading out. */
		void Noise(float Start, float Length, float Smooth, float Gain, float Decay, uint32 Seed, float Attack = 0.001f)
		{
			FNoise Rng(Seed);
			float Low = 0.f;
			const int32 First = Index(Start);
			const int32 Last = Index(Start + Length);
			for (int32 I = First; I < Last; ++I)
			{
				const float T = static_cast<float>(I - First) / SampleRate;
				Low += (Rng.Next() - Low) * Smooth;
				const float Envelope = FMath::Min(1.f, T / Attack) * FMath::Exp(-Decay * T) * FMath::Clamp((Length - T) / 0.004f, 0.f, 1.f);
				Samples[I] += Low * Envelope * Gain;
			}
		}

		TArray<uint8> ToPCM() const
		{
			TArray<uint8> Bytes;
			Bytes.SetNumUninitialized(Samples.Num() * 2);
			int16* Out = reinterpret_cast<int16*>(Bytes.GetData());
			for (int32 I = 0; I < Samples.Num(); ++I)
			{
				// Soft clipping, so loud mixes saturate instead of cracking.
				Out[I] = static_cast<int16>(FMath::Tanh(Samples[I]) * 32000.f);
			}
			return Bytes;
		}
	};

	TArray<uint8> Synthesize(EPonySound Sound)
	{
		switch (Sound)
		{
		case EPonySound::Empty:
		{
			// The dry click of an empty chamber.
			FTrack Track(0.12f);
			Track.Noise(0.f, 0.02f, 0.9f, 0.8f, 250.f, 31);
			Track.Tone(0.f, 0.03f, 2400.f, 2200.f, 0.3f, 150.f, 0.0005f);
			Track.Noise(0.05f, 0.015f, 0.9f, 0.4f, 300.f, 37);
			return Track.ToPCM();
		}
		case EPonySound::Reload:
		{
			// Lever back with a slide, then forward and locked.
			FTrack Track(0.75f);
			Track.Noise(0.f, 0.025f, 0.85f, 0.9f, 160.f, 41);
			Track.Tone(0.f, 0.05f, 1800.f, 1500.f, 0.25f, 90.f, 0.0005f);
			Track.Noise(0.03f, 0.18f, 0.35f, 0.25f, 6.f, 43, 0.03f);
			Track.Noise(0.45f, 0.03f, 0.85f, 1.0f, 140.f, 47);
			Track.Tone(0.45f, 0.08f, 1200.f, 1000.f, 0.35f, 60.f, 0.0005f);
			Track.Noise(0.52f, 0.02f, 0.9f, 0.6f, 200.f, 53);
			return Track.ToPCM();
		}
		case EPonySound::RoundStart:
		{
			// Two bells, up a fifth.
			FTrack Track(1.3f);
			Track.Tone(0.f, 0.8f, 880.f, 880.f, 0.4f, 4.f, 0.002f, 0.15f);
			Track.Tone(0.f, 0.8f, 2210.f, 2210.f, 0.08f, 7.f, 0.002f);
			Track.Tone(0.25f, 1.0f, 1320.f, 1320.f, 0.45f, 3.5f, 0.002f, 0.15f);
			Track.Tone(0.25f, 1.0f, 3300.f, 3300.f, 0.08f, 7.f, 0.002f);
			return Track.ToPCM();
		}
		case EPonySound::Wave:
		{
			FTrack Track(0.7f);
			Track.Tone(0.f, 0.3f, 988.f, 988.f, 0.35f, 7.f, 0.002f, 0.3f);
			Track.Tone(0.12f, 0.55f, 1319.f, 1319.f, 0.4f, 5.f, 0.002f, 0.3f);
			return Track.ToPCM();
		}
		case EPonySound::RoundEnd:
		{
			// Three bells going down.
			FTrack Track(1.8f);
			const float Notes[] = {1319.f, 1047.f, 784.f};
			for (int32 Note = 0; Note < 3; ++Note)
			{
				Track.Tone(Note * 0.28f, 1.2f, Notes[Note], Notes[Note], 0.4f, 3.f, 0.002f, 0.15f);
				Track.Tone(Note * 0.28f, 0.6f, Notes[Note] * 2.51f, Notes[Note] * 2.51f, 0.07f, 6.f, 0.002f);
			}
			return Track.ToPCM();
		}
		default:
			return TArray<uint8>();
		}
	}

	USoundWaveProcedural* MakeWave(float Seconds)
	{
		USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
		Wave->SetSampleRate(SampleRate);
		Wave->NumChannels = 1;
		Wave->Duration = Seconds;
		Wave->SoundGroup = SOUNDGROUP_Default;
		Wave->bLooping = false;
		return Wave;
	}
}

void PonySounds::Play(const UObject* WorldContext, EPonySound Sound, float Volume)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || Sound >= EPonySound::Count)
	{
		return;
	}
	// Each sound is made once and kept: a procedural wave plays its queue once, so each play gets a new wave.
	static TArray<TArray<uint8>> Cache;
	if (Cache.Num() == 0)
	{
		Cache.SetNum(static_cast<int32>(EPonySound::Count));
	}
	TArray<uint8>& PCM = Cache[static_cast<int32>(Sound)];
	if (PCM.Num() == 0)
	{
		PCM = Synthesize(Sound);
	}
	const float Seconds = PCM.Num() / 2.f / SampleRate;
	USoundWaveProcedural* Wave = MakeWave(Seconds);
	Wave->QueueAudio(PCM.GetData(), PCM.Num());
	UAudioComponent* Component = UGameplayStatics::SpawnSound2D(World, Wave, Volume, 1.f, 0.f, nullptr, false, true);
	if (!Component)
	{
		return;
	}
	// A procedural wave never ends by itself: stop it once its samples have played.
	TWeakObjectPtr<UAudioComponent> WeakComponent = Component;
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakComponent]()
	{
		if (UAudioComponent* Playing = WeakComponent.Get())
		{
			Playing->Stop();
		}
	}), Seconds + 0.1f, false);
}
