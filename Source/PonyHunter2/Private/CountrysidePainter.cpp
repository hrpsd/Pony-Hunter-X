// Copyright Sylvain Michel René Nowé 2026

#include "CountrysidePainter.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <utility>

namespace CountrysidePainter
{
namespace
{
	// ------------------------------------------------------------------------------------------
	// Math helpers
	// ------------------------------------------------------------------------------------------

	constexpr float Tau = 6.28318530718f;

	inline float Clamp01(float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); }
	inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
	inline float SmoothStep(float E0, float E1, float V)
	{
		const float T = Clamp01((V - E0) / (E1 - E0));
		return T * T * (3.f - 2.f * T);
	}
	/** Maps a [0, 1] noise value to [-1, 1]. */
	inline float Signed(float V) { return 2.f * V - 1.f; }

	struct FRGB
	{
		float R, G, B;
	};

	inline FRGB Mix(const FRGB& A, const FRGB& B, float T) { return FRGB{Lerp(A.R, B.R, T), Lerp(A.G, B.G, T), Lerp(A.B, B.B, T)}; }
	inline FRGB Mul(const FRGB& A, float S) { return FRGB{A.R * S, A.G * S, A.B * S}; }
	inline FRGB Add(const FRGB& A, const FRGB& B) { return FRGB{A.R + B.R, A.G + B.G, A.B + B.B}; }
	/** Brightens towards white without clipping hue too hard. */
	inline FRGB Lighten(const FRGB& A, float Amount) { return Mix(A, FRGB{1.f, 1.f, 0.92f}, Amount); }

	// Palette: a sunny summer afternoon, sun high on the left.
	constexpr FRGB SkyHorizon{0.99f, 0.93f, 0.80f};
	constexpr FRGB SkyLow{0.83f, 0.91f, 0.96f};
	constexpr FRGB SkyHigh{0.56f, 0.77f, 0.95f};
	constexpr FRGB SkyZenith{0.27f, 0.52f, 0.87f};
	constexpr FRGB SunGlow{1.00f, 0.95f, 0.76f};
	constexpr FRGB SunDisc{1.00f, 0.99f, 0.93f};
	constexpr FRGB HazeColor{0.80f, 0.87f, 0.93f};
	constexpr FRGB ShadowInk{0.08f, 0.14f, 0.05f};
	constexpr FRGB CloudLight{1.00f, 0.99f, 0.97f};
	constexpr FRGB CloudShadow{0.69f, 0.75f, 0.86f};
	constexpr FRGB BarkDark{0.27f, 0.19f, 0.12f};
	constexpr FRGB BarkLight{0.45f, 0.34f, 0.22f};
	constexpr FRGB WoodMid{0.56f, 0.42f, 0.27f};
	constexpr FRGB WoodDark{0.36f, 0.26f, 0.16f};
	constexpr FRGB WoodLight{0.74f, 0.60f, 0.42f};

	constexpr float HorizonZ = 440.f;
	constexpr float SunX = -620.f;
	constexpr float SunZ = 700.f;
	constexpr float SunRadius = 46.f;

	// ------------------------------------------------------------------------------------------
	// Hashing, random numbers and noise
	// ------------------------------------------------------------------------------------------

	inline uint32_t HashU(uint32_t X)
	{
		X ^= X >> 16;
		X *= 0x7feb352dU;
		X ^= X >> 15;
		X *= 0x846ca68bU;
		X ^= X >> 16;
		return X;
	}

	inline uint32_t Hash3(int32_t X, int32_t Y, uint32_t Seed)
	{
		return HashU(static_cast<uint32_t>(X) * 0x9E3779B1U + HashU(static_cast<uint32_t>(Y) * 0x85EBCA77U + HashU(Seed)));
	}

	inline float ToUnit(uint32_t H) { return static_cast<float>(H >> 8) * (1.f / 16777216.f); }

	inline int32_t WrapI(int32_t V, int32_t Period)
	{
		if (Period <= 0)
		{
			return V;
		}
		V %= Period;
		return V < 0 ? V + Period : V;
	}

	inline float Fade(float T) { return T * T * T * (T * (T * 6.f - 15.f) + 10.f); }

	/** Smooth value noise in [0, 1], periodic in X when Period > 0. */
	float Noise1(float X, int32_t Period, uint32_t Seed)
	{
		const float F = std::floor(X);
		const int32_t I = static_cast<int32_t>(F);
		const float A = ToUnit(Hash3(WrapI(I, Period), 0, Seed));
		const float B = ToUnit(Hash3(WrapI(I + 1, Period), 0, Seed));
		return Lerp(A, B, Fade(X - F));
	}

	/** Smooth 2D value noise in [0, 1], periodic in X when PeriodX > 0. */
	float Noise2(float X, float Y, int32_t PeriodX, uint32_t Seed)
	{
		const float FX = std::floor(X);
		const float FY = std::floor(Y);
		const int32_t IX = static_cast<int32_t>(FX);
		const int32_t IY = static_cast<int32_t>(FY);
		const int32_t X0 = WrapI(IX, PeriodX);
		const int32_t X1 = WrapI(IX + 1, PeriodX);
		const float TX = Fade(X - FX);
		const float TY = Fade(Y - FY);
		const float A = ToUnit(Hash3(X0, IY, Seed));
		const float B = ToUnit(Hash3(X1, IY, Seed));
		const float C = ToUnit(Hash3(X0, IY + 1, Seed));
		const float D = ToUnit(Hash3(X1, IY + 1, Seed));
		return Lerp(Lerp(A, B, TX), Lerp(C, D, TX), TY);
	}

	/** Periodic 1D fractal noise over U in [0, 1), in [0, 1]. */
	float Fbm1(float U, int32_t Cells, int32_t Octaves, uint32_t Seed)
	{
		float Sum = 0.f;
		float Amp = 0.5f;
		float Norm = 0.f;
		int32_t Period = Cells;
		for (int32_t Octave = 0; Octave < Octaves; ++Octave)
		{
			Sum += Amp * Noise1(U * Period, Period, Seed + Octave * 7919U);
			Norm += Amp;
			Amp *= 0.5f;
			Period *= 2;
		}
		return Sum / Norm;
	}

	/** 2D fractal noise sampled in texel coordinates, periodic over the canvas width when tiling. */
	struct FNoiseField
	{
		float ScaleX = 1.f;
		float ScaleY = 1.f;
		int32_t PeriodX = 0;
		int32_t Octaves = 1;
		uint32_t Seed = 0;

		FNoiseField(float FeatureX, float FeatureY, int32_t TileWidth, int32_t InOctaves, uint32_t InSeed)
			: Octaves(InOctaves)
			, Seed(InSeed)
		{
			if (TileWidth > 0)
			{
				const int32_t Cells = std::max(1, static_cast<int32_t>(std::lround(TileWidth / FeatureX)));
				ScaleX = static_cast<float>(Cells) / TileWidth;
				PeriodX = Cells;
			}
			else
			{
				ScaleX = 1.f / FeatureX;
			}
			ScaleY = 1.f / FeatureY;
		}

		float operator()(float X, float Y) const
		{
			float Sum = 0.f;
			float Amp = 0.5f;
			float Norm = 0.f;
			float SX = X * ScaleX;
			float SY = Y * ScaleY;
			int32_t Period = PeriodX;
			for (int32_t Octave = 0; Octave < Octaves; ++Octave)
			{
				Sum += Amp * Noise2(SX, SY, Period, Seed + Octave * 1013U);
				Norm += Amp;
				Amp *= 0.5f;
				SX *= 2.f;
				SY *= 2.f;
				Period *= 2;
			}
			return Sum / Norm;
		}
	};

	/** PCG32. */
	struct FRng
	{
		uint64_t State;

		FRng(uint32_t Seed, uint32_t Stream)
			: State(0x853c49e6748fea9bULL ^ (static_cast<uint64_t>(HashU(Seed + 0x632BE5ABU)) << 32) ^ HashU(Stream * 0x9E3779B9U + 1U))
		{
			Next();
			Next();
		}

		uint32_t Next()
		{
			const uint64_t Old = State;
			State = Old * 6364136223846793005ULL + 1442695040888963407ULL;
			const uint32_t XorShifted = static_cast<uint32_t>(((Old >> 18u) ^ Old) >> 27u);
			const uint32_t Rot = static_cast<uint32_t>(Old >> 59u);
			return (XorShifted >> Rot) | (XorShifted << ((32u - Rot) & 31u));
		}

		float F() { return ToUnit(Next()); }
		float Range(float A, float B) { return A + (B - A) * F(); }
		int32_t IRange(int32_t A, int32_t B) { return A + static_cast<int32_t>(Next() % static_cast<uint32_t>(B - A + 1)); }
		bool Chance(float P) { return F() < P; }
	};

	// ------------------------------------------------------------------------------------------
	// Canvas and anti-aliased shape primitives
	// ------------------------------------------------------------------------------------------

	struct FCanvas
	{
		int32_t W = 0;
		int32_t H = 0;
		bool bWrap = true;
		float D = 1.f; // texels per plane unit
		float TopZ = 0.f;
		float LeftX = 0.f;
		std::vector<float> Px; // straight-alpha RGBA

		FCanvas(const FLayerSpec& Spec, const FRGB& Clear, float ClearAlpha)
			: W(Spec.Width)
			, H(Spec.Height)
			, bWrap(Spec.bTileX)
			, D(Spec.TexelsPerUnit)
			, TopZ(Spec.TopZ)
			, LeftX(Spec.bTileX ? 0.f : Spec.LeftX)
		{
			Px.resize(static_cast<size_t>(W) * H * 4);
			for (size_t I = 0; I < Px.size(); I += 4)
			{
				Px[I + 0] = Clear.R;
				Px[I + 1] = Clear.G;
				Px[I + 2] = Clear.B;
				Px[I + 3] = ClearAlpha;
			}
		}

		/** Plane Z -> texel row (fractional). */
		float YOf(float Z) const { return (TopZ - Z) * D; }
		/** Texel row -> plane Z. */
		float ZOf(float Y) const { return TopZ - Y / D; }
		/** Texel column -> plane X. */
		float XOf(float X) const { return LeftX + X / D; }
		/** Plane units -> texels. */
		float T(float Units) const { return Units * D; }

		int32_t Column(int32_t X) const
		{
			if (bWrap)
			{
				return WrapI(X, W);
			}
			return (X >= 0 && X < W) ? X : -1;
		}

		void Blend(int32_t X, int32_t Y, const FRGB& Col, float Alpha)
		{
			if (Alpha <= 0.f || Y < 0 || Y >= H)
			{
				return;
			}
			const int32_t CX = Column(X);
			if (CX < 0)
			{
				return;
			}
			Alpha = std::min(Alpha, 1.f);
			float* P = &Px[(static_cast<size_t>(Y) * W + CX) * 4];
			const float DstA = P[3];
			const float OutA = Alpha + DstA * (1.f - Alpha);
			if (OutA <= 1e-6f)
			{
				return;
			}
			const float WS = Alpha / OutA;
			const float WD = 1.f - WS;
			P[0] = Col.R * WS + P[0] * WD;
			P[1] = Col.G * WS + P[1] * WD;
			P[2] = Col.B * WS + P[2] * WD;
			P[3] = OutA;
		}

		void Set(int32_t X, int32_t Y, const FRGB& Col, float Alpha)
		{
			float* P = &Px[(static_cast<size_t>(Y) * W + X) * 4];
			P[0] = Col.R;
			P[1] = Col.G;
			P[2] = Col.B;
			P[3] = Alpha;
		}
	};

	struct FPt
	{
		float X, Y;
	};

	/** Calls Fn(X, Y, CenterX, CenterY) for every texel whose square touches the box (X wraps on tiling canvases). */
	template <typename FnType>
	void ForBox(const FCanvas& C, float X0, float Y0, float X1, float Y1, FnType&& Fn)
	{
		int32_t IX0 = static_cast<int32_t>(std::floor(X0));
		int32_t IX1 = static_cast<int32_t>(std::ceil(X1));
		const int32_t IY0 = std::max(0, static_cast<int32_t>(std::floor(Y0)));
		const int32_t IY1 = std::min(C.H, static_cast<int32_t>(std::ceil(Y1)));
		if (!C.bWrap)
		{
			IX0 = std::max(IX0, 0);
			IX1 = std::min(IX1, C.W);
		}
		IX1 = std::min(IX1, IX0 + C.W);
		for (int32_t Y = IY0; Y < IY1; ++Y)
		{
			for (int32_t X = IX0; X < IX1; ++X)
			{
				Fn(X, Y, X + 0.5f, Y + 0.5f);
			}
		}
	}

	void FillCircle(FCanvas& C, float CX, float CY, float Radius, const FRGB& Col, float Alpha = 1.f)
	{
		ForBox(C, CX - Radius - 1.f, CY - Radius - 1.f, CX + Radius + 1.f, CY + Radius + 1.f, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			const float Dist = std::sqrt((SX - CX) * (SX - CX) + (SY - CY) * (SY - CY));
			const float Cov = Clamp01(Radius - Dist + 0.5f) * std::min(1.f, Radius * 2.f);
			if (Cov > 0.f)
			{
				C.Blend(X, Y, Col, Cov * Alpha);
			}
		});
	}

	void FillEllipse(FCanvas& C, float CX, float CY, float RX, float RY, const FRGB& Col, float Alpha = 1.f)
	{
		RX = std::max(RX, 0.3f);
		RY = std::max(RY, 0.3f);
		ForBox(C, CX - RX - 1.f, CY - RY - 1.f, CX + RX + 1.f, CY + RY + 1.f, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			const float DX = (SX - CX) / RX;
			const float DY = (SY - CY) / RY;
			const float K = std::sqrt(DX * DX + DY * DY);
			float Cov = 1.f;
			if (K > 1e-5f)
			{
				const float Grad = std::sqrt(DX * DX / (RX * RX) + DY * DY / (RY * RY)) / K;
				Cov = Clamp01(0.5f - (K - 1.f) / std::max(Grad, 1e-5f));
			}
			Cov *= std::min(1.f, std::min(RX, RY) * 2.f);
			if (Cov > 0.f)
			{
				C.Blend(X, Y, Col, Cov * Alpha);
			}
		});
	}

	/** Segment with a radius that tapers from RA (at A) to RB (at B). */
	void FillCapsule(FCanvas& C, float AX, float AY, float BX, float BY, float RA, float RB, const FRGB& Col, float Alpha = 1.f)
	{
		const float MaxR = std::max(RA, RB) + 1.f;
		const float VX = BX - AX;
		const float VY = BY - AY;
		const float Len2 = std::max(VX * VX + VY * VY, 1e-6f);
		ForBox(C, std::min(AX, BX) - MaxR, std::min(AY, BY) - MaxR, std::max(AX, BX) + MaxR, std::max(AY, BY) + MaxR, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			const float T = Clamp01(((SX - AX) * VX + (SY - AY) * VY) / Len2);
			const float PX = AX + VX * T - SX;
			const float PY = AY + VY * T - SY;
			const float Rad = Lerp(RA, RB, T);
			const float Cov = Clamp01(Rad - std::sqrt(PX * PX + PY * PY) + 0.5f) * std::min(1.f, Rad * 2.f);
			if (Cov > 0.f)
			{
				C.Blend(X, Y, Col, Cov * Alpha);
			}
		});
	}

	bool PointInPolygon(const FPt* P, int32_t N, float X, float Y)
	{
		bool bInside = false;
		for (int32_t I = 0, J = N - 1; I < N; J = I++)
		{
			if (((P[I].Y > Y) != (P[J].Y > Y)) && (X < (P[J].X - P[I].X) * (Y - P[I].Y) / (P[J].Y - P[I].Y) + P[I].X))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Even-odd polygon fill with 4x4 supersampled coverage. */
	void FillPolygon(FCanvas& C, std::initializer_list<FPt> Points, const FRGB& Col, float Alpha = 1.f)
	{
		const FPt* P = Points.begin();
		const int32_t N = static_cast<int32_t>(Points.size());
		float X0 = P[0].X, X1 = P[0].X, Y0 = P[0].Y, Y1 = P[0].Y;
		for (int32_t I = 1; I < N; ++I)
		{
			X0 = std::min(X0, P[I].X);
			X1 = std::max(X1, P[I].X);
			Y0 = std::min(Y0, P[I].Y);
			Y1 = std::max(Y1, P[I].Y);
		}
		ForBox(C, X0, Y0, X1, Y1, [&](int32_t X, int32_t Y, float, float)
		{
			int32_t Hits = 0;
			for (int32_t SY = 0; SY < 4; ++SY)
			{
				for (int32_t SX = 0; SX < 4; ++SX)
				{
					Hits += PointInPolygon(P, N, X + (SX + 0.5f) * 0.25f, Y + (SY + 0.5f) * 0.25f) ? 1 : 0;
				}
			}
			if (Hits > 0)
			{
				C.Blend(X, Y, Col, Hits / 16.f * Alpha);
			}
		});
	}

	void FillRect(FCanvas& C, float X0, float Y0, float X1, float Y1, const FRGB& Col, float Alpha = 1.f)
	{
		ForBox(C, X0, Y0, X1, Y1, [&](int32_t X, int32_t Y, float, float)
		{
			const float CovX = std::min(static_cast<float>(X) + 1.f, X1) - std::max(static_cast<float>(X), X0);
			const float CovY = std::min(static_cast<float>(Y) + 1.f, Y1) - std::max(static_cast<float>(Y), Y0);
			if (CovX > 0.f && CovY > 0.f)
			{
				C.Blend(X, Y, Col, std::min(CovX, 1.f) * std::min(CovY, 1.f) * Alpha);
			}
		});
	}

	// ------------------------------------------------------------------------------------------
	// Ridge profiles
	// ------------------------------------------------------------------------------------------

	/** One plane-unit Z value per texel column; Fn receives U in [0, 1). */
	template <typename FnType>
	std::vector<float> MakeProfile(int32_t W, FnType&& Fn)
	{
		std::vector<float> Z(static_cast<size_t>(W));
		for (int32_t X = 0; X < W; ++X)
		{
			Z[static_cast<size_t>(X)] = Fn((X + 0.5f) / W);
		}
		return Z;
	}

	/** Linear, wrapping lookup of a profile at a fractional texel X. */
	float SampleProfile(const std::vector<float>& Z, float X)
	{
		const int32_t W = static_cast<int32_t>(Z.size());
		const float F = std::floor(X - 0.5f);
		const int32_t I = static_cast<int32_t>(F);
		return Lerp(Z[static_cast<size_t>(WrapI(I, W))], Z[static_cast<size_t>(WrapI(I + 1, W))], X - 0.5f - F);
	}

	/** Lowest profile value under a footprint, so objects never float above a dip. */
	float MinProfile(const std::vector<float>& Z, float X0, float X1)
	{
		float Result = SampleProfile(Z, X0);
		for (float X = X0; X <= X1; X += 1.f)
		{
			Result = std::min(Result, SampleProfile(Z, X));
		}
		return std::min(Result, SampleProfile(Z, X1));
	}

	/** Fills everything below a ridge profile. Fn(X, Y, DepthBelowRidge, Alpha&) returns the colour. */
	template <typename FnType>
	void FillBelowProfile(FCanvas& C, const std::vector<float>& RidgeZ, FnType&& Fn)
	{
		std::vector<float> RidgeY(static_cast<size_t>(C.W));
		int32_t MinRow = C.H;
		for (int32_t X = 0; X < C.W; ++X)
		{
			RidgeY[static_cast<size_t>(X)] = C.YOf(RidgeZ[static_cast<size_t>(X)]);
			MinRow = std::min(MinRow, std::max(0, static_cast<int32_t>(std::floor(RidgeY[static_cast<size_t>(X)]))));
		}
		for (int32_t Y = MinRow; Y < C.H; ++Y)
		{
			const float Z = C.ZOf(Y + 0.5f);
			for (int32_t X = 0; X < C.W; ++X)
			{
				const float Cov = Clamp01(static_cast<float>(Y) + 1.f - RidgeY[static_cast<size_t>(X)]);
				if (Cov <= 0.f)
				{
					continue;
				}
				float Alpha = 1.f;
				const FRGB Col = Fn(X, Y, RidgeZ[static_cast<size_t>(X)] - Z, Alpha);
				C.Blend(X, Y, Col, Cov * Alpha);
			}
		}
	}

	/** Colour adjustment applied to everything drawn on a distant layer. */
	struct FTint
	{
		FRGB Haze = HazeColor;
		float Amount = 0.f;
		FRGB operator()(const FRGB& Col) const { return Mix(Col, Haze, Amount); }
	};

	/** Deferred drawing so objects can be painted far-to-near. */
	struct FDrawList
	{
		struct FItem
		{
			float Depth;
			std::function<void()> Draw;
		};
		std::vector<FItem> Items;

		void Add(float Depth, std::function<void()> Draw) { Items.push_back(FItem{Depth, std::move(Draw)}); }

		void Flush()
		{
			std::stable_sort(Items.begin(), Items.end(), [](const FItem& A, const FItem& B) { return A.Depth < B.Depth; });
			for (const FItem& Item : Items)
			{
				Item.Draw();
			}
			Items.clear();
		}
	};

	// ------------------------------------------------------------------------------------------
	// Props
	// ------------------------------------------------------------------------------------------

	void DrawGroundShadow(FCanvas& C, float X, float BaseY, float Width, const FTint& Tint, float Alpha = 0.26f)
	{
		FillEllipse(C, X + Width * 0.28f, BaseY + 0.2f, Width * 0.7f, std::max(0.7f, Width * 0.11f), Tint(ShadowInk), Alpha);
	}

	void DrawCanopy(FCanvas& C, FRng& Rng, float CX, float CY, float Radius, const FRGB& Leaf, const FTint& Tint)
	{
		struct FBlob
		{
			float X, Y, R;
		};
		FBlob Blobs[14];
		const int32_t Count = Radius < 5.f ? 3 : (Radius < 14.f ? 7 : 12);
		Blobs[0] = FBlob{CX, CY, Radius * 0.7f};
		for (int32_t I = 1; I < Count; ++I)
		{
			const float Angle = Rng.Range(0.f, Tau);
			const float Dist = Rng.Range(0.3f, 0.62f) * Radius;
			Blobs[I] = FBlob{CX + std::cos(Angle) * Dist * 1.1f, CY + std::sin(Angle) * Dist * 0.82f, Radius * Rng.Range(0.36f, 0.56f)};
		}

		const FRGB Dark = Tint(Mul(Leaf, 0.6f));
		const FRGB Mid = Tint(Leaf);
		const FRGB Light = Tint(Mix(Mul(Leaf, 1.3f), FRGB{0.95f, 0.95f, 0.55f}, 0.2f));
		for (int32_t I = 0; I < Count; ++I)
		{
			FillCircle(C, Blobs[I].X, Blobs[I].Y, Blobs[I].R, Dark);
		}
		for (int32_t I = 0; I < Count; ++I)
		{
			FillCircle(C, Blobs[I].X - Blobs[I].R * 0.14f, Blobs[I].Y - Blobs[I].R * 0.17f, Blobs[I].R * 0.8f, Mid);
		}
		for (int32_t I = 0; I < Count; ++I)
		{
			FillCircle(C, Blobs[I].X - Blobs[I].R * 0.33f, Blobs[I].Y - Blobs[I].R * 0.37f, Blobs[I].R * 0.42f, Light, 0.85f);
		}
		if (Radius > 12.f)
		{
			// Leaf speckles break up the cel shading.
			const int32_t Speckles = static_cast<int32_t>(Radius * 2.5f);
			for (int32_t I = 0; I < Speckles; ++I)
			{
				const FBlob& B = Blobs[Rng.IRange(0, Count - 1)];
				const float Angle = Rng.Range(0.f, Tau);
				const float Dist = std::sqrt(Rng.F()) * B.R * 0.85f;
				const float SX = B.X + std::cos(Angle) * Dist;
				const float SY = B.Y + std::sin(Angle) * Dist;
				const bool bUpperLeft = (SX - B.X) + (SY - B.Y) < 0.f;
				FillCircle(C, SX, SY, Rng.Range(0.7f, 1.6f) * (Radius / 30.f + 0.5f), bUpperLeft ? Light : Dark, 0.55f);
			}
		}
	}

	void DrawRoundTree(FCanvas& C, FRng& Rng, float X, float BaseY, float Radius, float TrunkH, const FRGB& Leaf, const FTint& Tint, bool bShadow)
	{
		if (bShadow)
		{
			DrawGroundShadow(C, X, BaseY, Radius * 1.5f, Tint);
		}
		const float TrunkW = std::max(0.5f, Radius * 0.12f);
		const float CY = BaseY - TrunkH - Radius * 0.55f;
		FillCapsule(C, X, BaseY, X + Radius * 0.05f, CY + Radius * 0.3f, TrunkW, TrunkW * 0.6f, Tint(BarkDark));
		FillCapsule(C, X - TrunkW * 0.35f, BaseY - 0.5f, X - TrunkW * 0.2f, CY + Radius * 0.4f, TrunkW * 0.4f, TrunkW * 0.2f, Tint(BarkLight));
		if (Radius > 10.f)
		{
			FillCapsule(C, X, CY + Radius * 0.55f, X - Radius * 0.45f, CY + Radius * 0.05f, TrunkW * 0.55f, TrunkW * 0.25f, Tint(BarkDark));
			FillCapsule(C, X + Radius * 0.03f, CY + Radius * 0.45f, X + Radius * 0.5f, CY - Radius * 0.05f, TrunkW * 0.5f, TrunkW * 0.22f, Tint(BarkDark));
		}
		DrawCanopy(C, Rng, X, CY, Radius, Leaf, Tint);
	}

	void DrawPoplar(FCanvas& C, float X, float BaseY, float Height, const FRGB& Leaf, const FTint& Tint)
	{
		const float RX = std::max(0.8f, Height * 0.13f);
		const float RY = Height * 0.46f;
		const float CY = BaseY - Height * 0.52f;
		FillCapsule(C, X, BaseY, X, CY + RY * 0.8f, std::max(0.4f, RX * 0.15f), std::max(0.3f, RX * 0.1f), Tint(BarkDark));
		FillEllipse(C, X, CY, RX, RY, Tint(Mul(Leaf, 0.66f)));
		FillEllipse(C, X - RX * 0.22f, CY - RY * 0.04f, RX * 0.68f, RY * 0.93f, Tint(Leaf));
		FillEllipse(C, X - RX * 0.42f, CY - RY * 0.14f, RX * 0.3f, RY * 0.72f, Tint(Mul(Leaf, 1.3f)), 0.7f);
	}

	void DrawConifer(FCanvas& C, float X, float BaseY, float Height, const FRGB& Leaf, const FTint& Tint)
	{
		FillCapsule(C, X, BaseY, X, BaseY - Height * 0.3f, std::max(0.5f, Height * 0.035f), std::max(0.4f, Height * 0.025f), Tint(BarkDark));
		const FRGB Dark = Tint(Mul(Leaf, 0.68f));
		const FRGB Lit = Tint(Mul(Leaf, 1.12f));
		for (int32_t Tier = 0; Tier < 4; ++Tier)
		{
			const float Top = BaseY - Height + Tier * Height * 0.19f;
			const float Bottom = Top + Height * 0.34f;
			const float Half = Height * (0.13f + 0.065f * Tier);
			FillPolygon(C, {{X, Top}, {X + Half, Bottom}, {X - Half, Bottom}}, Dark);
			FillPolygon(C, {{X, Top}, {X - Half * 0.08f, Bottom - Height * 0.02f}, {X - Half * 0.95f, Bottom}}, Lit);
		}
	}

	struct FHouseStyle
	{
		FRGB Wall;
		FRGB Roof;
		bool bChimney = true;
		bool bBarnDoor = false;
	};

	/** Two-and-a-half-D cottage: lit gable end on the left, long wall facing the viewer. */
	void DrawHouse(FCanvas& C, float X, float BaseY, float Width, float Height, const FHouseStyle& Style, const FTint& Tint, bool bShadow)
	{
		const float GableW = Width * 0.36f;
		const float RoofH = Height * 0.78f;
		const float X0 = X - Width * 0.5f;
		const float XG = X0 + GableW;
		const float X1 = X + Width * 0.5f;
		const float Top = BaseY - Height;
		const float ApexX = (X0 + XG) * 0.5f;
		const float ApexY = Top - RoofH;
		const float Overhang = std::max(0.4f, Width * 0.03f);
		const float Line = std::max(0.3f, Width * 0.012f);

		if (bShadow)
		{
			DrawGroundShadow(C, X, BaseY, Width * 0.9f, Tint, 0.3f);
		}
		if (Style.bChimney)
		{
			const float CX = ApexX + (X1 - XG) * 0.66f;
			FillRect(C, CX, ApexY - Height * 0.24f, CX + std::max(0.8f, Width * 0.055f), ApexY + RoofH * 0.4f, Tint(Mul(Style.Roof, 0.78f)));
		}
		FillPolygon(C, {{X0, BaseY}, {X0, Top}, {ApexX, ApexY}, {XG, Top}, {XG, BaseY}}, Tint(Lighten(Style.Wall, 0.08f)));
		FillRect(C, XG, Top, X1, BaseY, Tint(Mul(Style.Wall, 0.82f)));
		FillPolygon(C, {{ApexX, ApexY}, {ApexX + (X1 - XG) + Overhang, ApexY}, {X1 + Overhang, Top + Overhang}, {XG, Top + Overhang}}, Tint(Style.Roof));
		// Gable edge and the shadow line under the eave.
		FillCapsule(C, ApexX, ApexY, XG + Overhang * 0.5f, Top + Overhang, Line, Line, Tint(Mul(Style.Roof, 0.6f)));
		FillCapsule(C, XG, Top + Overhang + Line, X1, Top + Overhang + Line, Line, Line, Tint(Mul(Style.Wall, 0.55f)), 0.6f);
		FillCapsule(C, ApexX, ApexY, ApexX + (X1 - XG) + Overhang, ApexY, Line * 0.8f, Line * 0.8f, Tint(Lighten(Style.Roof, 0.25f)), 0.8f);

		if (Width < 14.f)
		{
			return;
		}
		const FRGB Glass = Tint(FRGB{0.22f, 0.28f, 0.36f});
		const FRGB Frame = Tint(FRGB{0.96f, 0.95f, 0.9f});
		const float WinW = std::max(1.f, Height * 0.2f);
		const float WinH = std::max(1.2f, Height * 0.27f);
		if (Style.bBarnDoor)
		{
			const float DX0 = Lerp(XG, X1, 0.32f);
			const float DX1 = Lerp(XG, X1, 0.68f);
			const float DY0 = Top + Height * 0.25f;
			FillRect(C, DX0, DY0, DX1, BaseY, Tint(Mul(Style.Wall, 0.6f)));
			const float Trim = std::max(0.4f, Width * 0.012f);
			FillCapsule(C, DX0, DY0, DX1, BaseY, Trim, Trim, Frame);
			FillCapsule(C, DX1, DY0, DX0, BaseY, Trim, Trim, Frame);
			FillCapsule(C, DX0, DY0, DX1, DY0, Trim, Trim, Frame);
			FillCapsule(C, DX0, DY0, DX0, BaseY, Trim, Trim, Frame);
			FillCapsule(C, DX1, DY0, DX1, BaseY, Trim, Trim, Frame);
			FillCapsule(C, ApexX, ApexY, X0, Top, Trim, Trim, Frame);
			FillCapsule(C, ApexX, ApexY, XG, Top, Trim, Trim, Frame);
			FillRect(C, ApexX - WinW * 0.5f, Top - RoofH * 0.45f, ApexX + WinW * 0.5f, Top - RoofH * 0.45f + WinH * 0.8f, Glass);
			return;
		}
		const int32_t Windows = std::max(1, static_cast<int32_t>((X1 - XG) / (WinW * 2.8f)));
		const int32_t DoorSlot = Windows / 2;
		for (int32_t I = 0; I < Windows; ++I)
		{
			const float WX = Lerp(XG, X1, (I + 0.5f) / Windows);
			if (I == DoorSlot && Windows > 1)
			{
				FillRect(C, WX - WinW * 0.55f, BaseY - Height * 0.52f, WX + WinW * 0.55f, BaseY, Tint(FRGB{0.45f, 0.25f, 0.16f}));
				continue;
			}
			FillRect(C, WX - WinW * 0.6f, Top + Height * 0.28f - WinH * 0.1f, WX + WinW * 0.6f, Top + Height * 0.28f + WinH * 1.1f, Frame);
			FillRect(C, WX - WinW * 0.45f, Top + Height * 0.28f, WX + WinW * 0.45f, Top + Height * 0.28f + WinH, Glass);
		}
		FillRect(C, ApexX - WinW * 0.45f, Top - RoofH * 0.1f, ApexX + WinW * 0.45f, Top + Height * 0.15f, Glass);
	}

	void DrawSilo(FCanvas& C, float X, float BaseY, float Width, float Height, const FTint& Tint, bool bShadow)
	{
		if (bShadow)
		{
			DrawGroundShadow(C, X, BaseY, Width * 1.3f, Tint, 0.3f);
		}
		const FRGB Lit{0.86f, 0.87f, 0.86f};
		const FRGB Shade{0.55f, 0.58f, 0.6f};
		FillEllipse(C, X, BaseY - Height, Width * 0.5f, Width * 0.42f, Tint(Mix(Lit, Shade, 0.35f)));
		FillEllipse(C, X - Width * 0.15f, BaseY - Height - Width * 0.12f, Width * 0.2f, Width * 0.16f, Tint(Lighten(Lit, 0.4f)), 0.8f);
		const int32_t Strips = std::max(2, static_cast<int32_t>(Width / 1.5f));
		for (int32_t I = 0; I < Strips; ++I)
		{
			const float T0 = static_cast<float>(I) / Strips;
			const float T1 = static_cast<float>(I + 1) / Strips;
			const float Light = 1.f - std::pow(std::abs(T0 - 0.28f) / 0.72f, 0.8f);
			FillRect(C, X - Width * 0.5f + Width * T0, BaseY - Height, X - Width * 0.5f + Width * T1, BaseY, Tint(Mix(Shade, Lit, Clamp01(Light))));
		}
		for (int32_t Band = 1; Band < 6; ++Band)
		{
			const float BY = BaseY - Height * Band / 6.f;
			FillRect(C, X - Width * 0.5f, BY, X + Width * 0.5f, BY + std::max(0.35f, Width * 0.04f), Tint(Mul(Shade, 0.8f)), 0.6f);
		}
	}

	void DrawChurch(FCanvas& C, float X, float BaseY, float Size, const FTint& Tint, bool bShadow)
	{
		const FHouseStyle Nave{FRGB{0.93f, 0.9f, 0.83f}, FRGB{0.38f, 0.4f, 0.47f}, false, false};
		DrawHouse(C, X + Size * 0.3f, BaseY, Size, Size * 0.4f, Nave, Tint, bShadow);
		const float TW = Size * 0.24f;
		const float TX0 = X - Size * 0.38f;
		const float TTop = BaseY - Size * 0.86f;
		const FRGB Stone{0.9f, 0.87f, 0.8f};
		FillRect(C, TX0, TTop, TX0 + TW, BaseY, Tint(Mul(Stone, 0.86f)));
		FillRect(C, TX0, TTop, TX0 + TW * 0.45f, BaseY, Tint(Lighten(Stone, 0.1f)));
		const float SpireTop = TTop - Size * 0.62f;
		FillPolygon(C, {{TX0 - TW * 0.06f, TTop}, {TX0 + TW * 0.5f, SpireTop}, {TX0 + TW * 1.06f, TTop}}, Tint(FRGB{0.3f, 0.33f, 0.4f}));
		FillPolygon(C, {{TX0 - TW * 0.06f, TTop}, {TX0 + TW * 0.5f, SpireTop}, {TX0 + TW * 0.42f, TTop}}, Tint(FRGB{0.45f, 0.48f, 0.56f}));
		if (Size > 20.f)
		{
			FillCircle(C, TX0 + TW * 0.5f, TTop + Size * 0.14f, TW * 0.22f, Tint(FRGB{0.98f, 0.97f, 0.92f}));
			FillCircle(C, TX0 + TW * 0.5f, TTop + Size * 0.14f, TW * 0.14f, Tint(FRGB{0.25f, 0.27f, 0.33f}));
			FillRect(C, TX0 + TW * 0.35f, TTop + Size * 0.3f, TX0 + TW * 0.65f, TTop + Size * 0.42f, Tint(FRGB{0.2f, 0.22f, 0.28f}));
		}
		const float Cross = std::max(0.35f, Size * 0.012f);
		FillCapsule(C, TX0 + TW * 0.5f, SpireTop, TX0 + TW * 0.5f, SpireTop - Size * 0.1f, Cross, Cross, Tint(FRGB{0.35f, 0.3f, 0.2f}));
		FillCapsule(C, TX0 + TW * 0.5f - Size * 0.03f, SpireTop - Size * 0.07f, TX0 + TW * 0.5f + Size * 0.03f, SpireTop - Size * 0.07f, Cross, Cross, Tint(FRGB{0.35f, 0.3f, 0.2f}));
	}

	void DrawWindmill(FCanvas& C, float X, float BaseY, float Height, float SailAngle, const FTint& Tint, bool bShadow)
	{
		const float WB = Height * 0.36f;
		const float WT = Height * 0.2f;
		const float Top = BaseY - Height;
		if (bShadow)
		{
			DrawGroundShadow(C, X, BaseY, WB * 1.4f, Tint, 0.3f);
		}
		const FRGB Wall{0.93f, 0.91f, 0.86f};
		FillPolygon(C, {{X - WB * 0.5f, BaseY}, {X - WT * 0.5f, Top}, {X + WT * 0.5f, Top}, {X + WB * 0.5f, BaseY}}, Tint(Mul(Wall, 0.78f)));
		FillPolygon(C, {{X - WB * 0.5f, BaseY}, {X - WT * 0.5f, Top}, {X - WT * 0.05f, Top}, {X - WB * 0.08f, BaseY}}, Tint(Lighten(Wall, 0.1f)));
		FillRect(C, X - WB * 0.12f, BaseY - Height * 0.2f, X + WB * 0.1f, BaseY, Tint(FRGB{0.4f, 0.26f, 0.16f}));
		FillRect(C, X - WT * 0.15f, Top + Height * 0.32f, X + WT * 0.15f, Top + Height * 0.42f, Tint(FRGB{0.25f, 0.28f, 0.35f}));
		FillEllipse(C, X, Top, WT * 0.78f, Height * 0.11f, Tint(FRGB{0.42f, 0.28f, 0.2f}));
		FillEllipse(C, X - WT * 0.2f, Top - Height * 0.04f, WT * 0.35f, Height * 0.05f, Tint(FRGB{0.58f, 0.42f, 0.3f}), 0.8f);

		const float HubX = X + WT * 0.15f;
		const float HubY = Top - Height * 0.02f;
		const float Len = Height * 0.62f;
		const float Spar = std::max(0.35f, Height * 0.012f);
		for (int32_t Blade = 0; Blade < 4; ++Blade)
		{
			const float A = SailAngle + Blade * Tau * 0.25f;
			const float DX = std::cos(A);
			const float DY = std::sin(A);
			const float PX = -DY;
			const float PY = DX;
			auto At = [&](float Along, float Across) { return FPt{HubX + DX * Len * Along + PX * Len * Across, HubY + DY * Len * Along + PY * Len * Across}; };
			const FPt P0 = At(0.22f, 0.03f), P1 = At(0.98f, 0.03f), P2 = At(0.98f, 0.2f), P3 = At(0.22f, 0.2f);
			FillPolygon(C, {P0, P1, P2, P3}, Tint(FRGB{0.95f, 0.92f, 0.84f}), 0.92f);
			if (Height > 30.f)
			{
				for (int32_t Rung = 0; Rung <= 5; ++Rung)
				{
					const float Along = Lerp(0.24f, 0.96f, Rung / 5.f);
					const FPt R0 = At(Along, 0.03f), R1 = At(Along, 0.2f);
					FillCapsule(C, R0.X, R0.Y, R1.X, R1.Y, Spar * 0.5f, Spar * 0.5f, Tint(WoodDark), 0.6f);
				}
				const FPt E0 = At(0.22f, 0.2f), E1 = At(0.98f, 0.2f);
				FillCapsule(C, E0.X, E0.Y, E1.X, E1.Y, Spar * 0.5f, Spar * 0.5f, Tint(WoodDark), 0.6f);
			}
			FillCapsule(C, HubX, HubY, HubX + DX * Len, HubY + DY * Len, Spar, Spar * 0.7f, Tint(WoodDark));
		}
		FillCircle(C, HubX, HubY, Spar * 2.2f, Tint(FRGB{0.25f, 0.18f, 0.12f}));
	}

	void DrawSheep(FCanvas& C, FRng& Rng, float X, float BaseY, float Size, bool bFaceLeft, const FTint& Tint)
	{
		const float Dir = bFaceLeft ? -1.f : 1.f;
		const FRGB Leg{0.18f, 0.16f, 0.15f};
		DrawGroundShadow(C, X, BaseY, Size * 0.7f, Tint, 0.25f);
		const float LegW = std::max(0.35f, Size * 0.05f);
		for (float LX : {-0.28f, -0.12f, 0.14f, 0.3f})
		{
			FillCapsule(C, X + LX * Size, BaseY - Size * 0.35f, X + LX * Size, BaseY, LegW, LegW, Tint(Leg));
		}
		const float BY = BaseY - Size * 0.52f;
		FillEllipse(C, X, BY, Size * 0.48f, Size * 0.3f, Tint(FRGB{0.78f, 0.77f, 0.72f}));
		for (int32_t I = 0; I < 6; ++I)
		{
			FillCircle(C, X + Rng.Range(-0.32f, 0.26f) * Size, BY + Rng.Range(-0.2f, 0.05f) * Size, Size * Rng.Range(0.13f, 0.2f), Tint(FRGB{0.97f, 0.96f, 0.92f}));
		}
		FillEllipse(C, X + Dir * Size * 0.5f, BY - Size * 0.04f, Size * 0.15f, Size * 0.12f, Tint(Leg));
		FillEllipse(C, X + Dir * Size * 0.42f, BY - Size * 0.12f, Size * 0.07f, Size * 0.04f, Tint(Leg));
	}

	void DrawCow(FCanvas& C, FRng& Rng, float X, float BaseY, float Size, bool bFaceLeft, const FTint& Tint)
	{
		const float Dir = bFaceLeft ? -1.f : 1.f;
		const FRGB Hide{0.97f, 0.96f, 0.93f};
		const FRGB Patch{0.13f, 0.12f, 0.12f};
		DrawGroundShadow(C, X, BaseY, Size * 0.75f, Tint, 0.25f);
		const float LegW = std::max(0.4f, Size * 0.055f);
		for (float LX : {-0.3f, -0.18f, 0.2f, 0.32f})
		{
			FillCapsule(C, X + LX * Size, BaseY - Size * 0.4f, X + LX * Size, BaseY, LegW, LegW * 0.9f, Tint(Mul(Hide, 0.85f)));
		}
		const float BY = BaseY - Size * 0.56f;
		FillCapsule(C, X - Size * 0.3f, BY, X + Size * 0.3f, BY, Size * 0.2f, Size * 0.2f, Tint(Hide));
		for (int32_t I = 0; I < 3; ++I)
		{
			FillEllipse(C, X + Rng.Range(-0.3f, 0.25f) * Size, BY + Rng.Range(-0.08f, 0.06f) * Size, Size * Rng.Range(0.07f, 0.12f), Size * Rng.Range(0.06f, 0.1f), Tint(Patch));
		}
		FillEllipse(C, X + Dir * Size * 0.55f, BY - Size * 0.04f, Size * 0.13f, Size * 0.11f, Tint(Hide));
		FillEllipse(C, X + Dir * Size * 0.62f, BY + Size * 0.03f, Size * 0.07f, Size * 0.055f, Tint(FRGB{0.9f, 0.68f, 0.66f}));
		FillEllipse(C, X + Dir * Size * 0.5f, BY - Size * 0.12f, Size * 0.06f, Size * 0.035f, Tint(Patch));
		FillCapsule(C, X - Dir * Size * 0.48f, BY - Size * 0.08f, X - Dir * Size * 0.54f, BY + Size * 0.24f, LegW * 0.5f, LegW * 0.4f, Tint(Mul(Hide, 0.8f)));
	}

	void DrawHayBale(FCanvas& C, float X, float BaseY, float Radius, const FTint& Tint)
	{
		const FRGB Straw{0.91f, 0.78f, 0.42f};
		DrawGroundShadow(C, X, BaseY, Radius * 1.6f, Tint, 0.3f);
		const float CY = BaseY - Radius;
		FillRect(C, X, CY - Radius, X + Radius * 0.9f, BaseY, Tint(Mul(Straw, 0.78f)));
		FillEllipse(C, X + Radius * 0.9f, CY, Radius * 0.3f, Radius, Tint(Mul(Straw, 0.7f)));
		FillCircle(C, X, CY, Radius, Tint(Straw));
		for (float Ring : {0.75f, 0.5f, 0.25f})
		{
			FillCircle(C, X, CY, Radius * Ring + 0.6f, Tint(Mul(Straw, 0.8f)), 0.7f);
			FillCircle(C, X, CY, Radius * Ring, Tint(Lighten(Straw, 0.12f * Ring)));
		}
		FillCircle(C, X - Radius * 0.35f, CY - Radius * 0.35f, Radius * 0.3f, Tint(Lighten(Straw, 0.35f)), 0.45f);
	}

	void DrawBlade(FCanvas& C, float X, float BaseY, float Len, float Lean, float Width, const FRGB& Col, float Alpha = 1.f)
	{
		const float P1X = X + Lean * 0.2f;
		const float P1Y = BaseY - Len * 0.55f;
		const float P2X = X + Lean;
		const float P2Y = BaseY - Len;
		const int32_t Segments = Len > 10.f ? 3 : 2;
		float PrevX = X;
		float PrevY = BaseY;
		float PrevW = Width;
		for (int32_t S = 1; S <= Segments; ++S)
		{
			const float T = static_cast<float>(S) / Segments;
			const float A = (1.f - T) * (1.f - T);
			const float B = 2.f * (1.f - T) * T;
			const float CT = T * T;
			const float PX = A * X + B * P1X + CT * P2X;
			const float PY = A * BaseY + B * P1Y + CT * P2Y;
			const float NextW = Width * (1.f - T) + 0.12f * T;
			FillCapsule(C, PrevX, PrevY, PX, PY, PrevW, NextW, Col, Alpha);
			PrevX = PX;
			PrevY = PY;
			PrevW = NextW;
		}
	}

	enum class EFlower : int32_t
	{
		Poppy,
		Daisy,
		Buttercup,
		Cornflower,
		Clover,
		Count
	};

	void DrawFlower(FCanvas& C, FRng& Rng, EFlower Type, float X, float Y, float Size)
	{
		const FRGB Stem{0.24f, 0.5f, 0.16f};
		FillCapsule(C, X + Rng.Range(-0.4f, 0.4f) * Size, Y + Size * 2.4f, X, Y, std::max(0.3f, Size * 0.1f), std::max(0.25f, Size * 0.08f), Stem);
		switch (Type)
		{
		case EFlower::Poppy:
		{
			const FRGB Red{0.87f, 0.14f, 0.1f};
			for (int32_t I = 0; I < 4; ++I)
			{
				const float A = I * Tau * 0.25f + 0.4f;
				FillCircle(C, X + std::cos(A) * Size * 0.42f, Y + std::sin(A) * Size * 0.3f, Size * 0.5f, Mul(Red, I < 2 ? 0.85f : 1.f));
			}
			FillCircle(C, X - Size * 0.2f, Y - Size * 0.2f, Size * 0.25f, FRGB{1.f, 0.45f, 0.35f}, 0.7f);
			FillCircle(C, X, Y, Size * 0.22f, FRGB{0.12f, 0.08f, 0.1f});
			break;
		}
		case EFlower::Daisy:
		{
			const float Rot = Rng.Range(0.f, 1.f);
			for (int32_t I = 0; I < 9; ++I)
			{
				const float A = I * Tau / 9.f + Rot;
				FillCapsule(C, X, Y, X + std::cos(A) * Size * 0.95f, Y + std::sin(A) * Size * 0.7f, Size * 0.14f, Size * 0.2f, FRGB{0.98f, 0.98f, 0.95f});
			}
			FillCircle(C, X, Y, Size * 0.3f, FRGB{0.98f, 0.78f, 0.15f});
			FillCircle(C, X - Size * 0.08f, Y - Size * 0.08f, Size * 0.14f, FRGB{1.f, 0.9f, 0.45f});
			break;
		}
		case EFlower::Buttercup:
		{
			for (int32_t I = 0; I < 5; ++I)
			{
				const float A = I * Tau / 5.f;
				FillCircle(C, X + std::cos(A) * Size * 0.3f, Y + std::sin(A) * Size * 0.25f, Size * 0.36f, FRGB{0.99f, 0.84f, 0.1f});
			}
			FillCircle(C, X - Size * 0.12f, Y - Size * 0.12f, Size * 0.18f, FRGB{1.f, 0.97f, 0.6f});
			break;
		}
		case EFlower::Cornflower:
		{
			for (int32_t I = 0; I < 7; ++I)
			{
				const float A = I * Tau / 7.f;
				FillCapsule(C, X, Y, X + std::cos(A) * Size * 0.8f, Y + std::sin(A) * Size * 0.65f, Size * 0.1f, Size * 0.2f, FRGB{0.32f, 0.46f, 0.92f});
			}
			FillCircle(C, X, Y, Size * 0.2f, FRGB{0.2f, 0.2f, 0.5f});
			break;
		}
		default:
		{
			FillEllipse(C, X, Y, Size * 0.4f, Size * 0.5f, FRGB{0.82f, 0.45f, 0.7f});
			FillEllipse(C, X - Size * 0.12f, Y - Size * 0.15f, Size * 0.18f, Size * 0.22f, FRGB{0.95f, 0.7f, 0.88f}, 0.8f);
			break;
		}
		}
	}

	void DrawRock(FCanvas& C, FRng& Rng, float X, float BaseY, float Size)
	{
		DrawGroundShadow(C, X, BaseY, Size * 1.1f, FTint{}, 0.3f);
		const float H = Size * Rng.Range(0.45f, 0.7f);
		const float J = Size * 0.08f;
		const FRGB Stone{0.6f, 0.6f, 0.56f};
		FillPolygon(C, {{X - Size * 0.5f, BaseY}, {X - Size * 0.42f + Rng.Range(-J, J), BaseY - H * 0.6f}, {X - Size * 0.18f, BaseY - H + Rng.Range(-J, J)}, {X + Size * 0.2f, BaseY - H * 0.92f}, {X + Size * 0.45f, BaseY - H * 0.45f + Rng.Range(-J, J)}, {X + Size * 0.52f, BaseY}}, Mul(Stone, 0.78f));
		FillPolygon(C, {{X - Size * 0.44f, BaseY - H * 0.1f}, {X - Size * 0.38f, BaseY - H * 0.6f}, {X - Size * 0.16f, BaseY - H * 0.92f}, {X + Size * 0.12f, BaseY - H * 0.84f}, {X - Size * 0.05f, BaseY - H * 0.4f}}, Lighten(Stone, 0.18f));
		FillCapsule(C, X - Size * 0.05f, BaseY - H * 0.4f, X + Size * 0.25f, BaseY - H * 0.1f, std::max(0.3f, Size * 0.015f), std::max(0.3f, Size * 0.015f), Mul(Stone, 0.5f), 0.6f);
	}

	// ------------------------------------------------------------------------------------------
	// Layers
	// ------------------------------------------------------------------------------------------

	FRGB SkyGradient(float T)
	{
		if (T < 0.1f)
		{
			return Mix(SkyHorizon, SkyLow, T / 0.1f);
		}
		if (T < 0.4f)
		{
			return Mix(SkyLow, SkyHigh, (T - 0.1f) / 0.3f);
		}
		return Mix(SkyHigh, SkyZenith, std::pow((T - 0.4f) / 0.6f, 0.85f));
	}

	void PaintSky(FCanvas& C, uint32_t Seed)
	{
		const FNoiseField Cirrus(C.T(900.f), C.T(36.f), 0, 4, Seed ^ 0xC1u);
		const FNoiseField Thin(C.T(500.f), C.T(260.f), 0, 3, Seed ^ 0xC2u);
		for (int32_t Y = 0; Y < C.H; ++Y)
		{
			const float Z = C.ZOf(Y + 0.5f);
			const float T = Clamp01((Z - HorizonZ) / (1350.f - HorizonZ));
			const FRGB Base = SkyGradient(T);
			for (int32_t X = 0; X < C.W; ++X)
			{
				const float PX = C.XOf(X + 0.5f);
				const float DX = PX - SunX;
				const float DZ = Z - SunZ;
				const float Dist = std::sqrt(DX * DX + DZ * DZ);
				FRGB Col = Base;
				// Warm light pooling along the horizon, strongest under the sun.
				Col = Mix(Col, SkyHorizon, std::exp(-std::abs(Z - HorizonZ) / 160.f) * (0.25f + 0.25f * std::exp(-std::abs(DX) / 1400.f)));
				const float Glow = 0.55f * std::exp(-Dist / 115.f) + 0.3f * std::exp(-Dist / 420.f) + 0.08f * std::exp(-Dist / 1300.f);
				Col = Mix(Col, SunGlow, Clamp01(Glow));
				// High wispy cirrus.
				const float Wisp = SmoothStep(0.57f, 0.78f, Cirrus(static_cast<float>(X), static_cast<float>(Y))) * SmoothStep(0.15f, 0.6f, T) * (0.3f + 0.4f * Thin(static_cast<float>(X), static_cast<float>(Y)));
				Col = Mix(Col, FRGB{1.f, 1.f, 1.f}, Wisp);
				Col = Mix(Col, SunDisc, Clamp01((SunRadius - Dist) * C.D + 0.5f));
				C.Set(X, Y, Col, 1.f);
			}
		}
	}

	void PaintCumulus(FCanvas& C, FRng& Rng, const FNoiseField& Wobble, float CX, float BaseY, float Width, float Height, float Opacity, float Altitude)
	{
		struct FPuff
		{
			float X, Y, R;
		};
		std::vector<FPuff> Puffs;
		const int32_t Count = std::min(34, 7 + static_cast<int32_t>(Width / 14.f));
		for (int32_t I = 0; I < Count; ++I)
		{
			const float U = Rng.Range(-0.5f, 0.5f);
			const float Dome = 1.f - 4.f * U * U;
			const float R = Height * (0.26f + 0.4f * Dome) * Rng.Range(0.7f, 1.05f);
			const float PX = CX + U * (Width - R);
			const float PY = BaseY - R * Rng.Range(0.35f, 0.7f) - Height * 0.5f * Dome * Rng.Range(0.2f, 1.f);
			Puffs.push_back(FPuff{PX, PY, R});
		}
		float X0 = 1e9f, X1 = -1e9f, Y0 = 1e9f;
		for (const FPuff& P : Puffs)
		{
			X0 = std::min(X0, P.X - P.R);
			X1 = std::max(X1, P.X + P.R);
			Y0 = std::min(Y0, P.Y - P.R);
		}
		const float LX = -0.62f;
		const float LY = -0.78f;
		const FRGB Low = Mix(CloudShadow, FRGB{0.86f, 0.82f, 0.82f}, 0.3f * (1.f - Altitude));
		ForBox(C, X0 - 2.f, Y0 - 2.f, X1 + 2.f, BaseY + 3.f, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			float Density = 0.f;
			float Lit = 0.f;
			const float Wob = Wobble(SX, SY) - 0.5f;
			for (const FPuff& P : Puffs)
			{
				const float DX = SX - P.X;
				const float DY = SY - P.Y;
				const float Dist = std::sqrt(DX * DX + DY * DY) + Wob * P.R * 0.3f;
				const float Soft = std::max(1.5f, P.R * 0.12f);
				const float Cov = SmoothStep(P.R, P.R - Soft, Dist);
				if (Cov <= 0.f)
				{
					continue;
				}
				Density = std::max(Density, Cov);
				const float L = Clamp01(0.5f + 0.62f * (DX * LX + DY * LY) / P.R);
				Lit = std::max(Lit, Cov * L);
			}
			if (Density <= 0.f)
			{
				return;
			}
			Density *= SmoothStep(BaseY + 2.5f, BaseY - 3.f, SY);
			const float HeightShade = SmoothStep(BaseY, BaseY - Height * 1.2f, SY);
			const float Shade = Clamp01(0.6f * Lit + 0.5f * HeightShade);
			C.Blend(X, Y, Mix(Low, CloudLight, Shade), Density * Opacity);
		});
	}

	void PaintClouds(FCanvas& C, uint32_t Seed)
	{
		FRng Rng(Seed, 11);
		const FNoiseField Wobble(C.T(28.f), C.T(28.f), C.W, 2, Seed ^ 0x51u);

		// Faint stratus streaks low over the horizon.
		for (int32_t I = 0; I < 10; ++I)
		{
			const float X = Rng.Range(0.f, static_cast<float>(C.W));
			const float Y = C.YOf(Rng.Range(475.f, 560.f));
			FillEllipse(C, X, Y, C.T(Rng.Range(250.f, 600.f)), C.T(Rng.Range(6.f, 14.f)), FRGB{0.99f, 0.97f, 0.93f}, Rng.Range(0.15f, 0.3f));
		}

		const int32_t Count = 18;
		for (int32_t I = 0; I < Count; ++I)
		{
			const float CX = (I + Rng.Range(-0.3f, 0.3f)) * C.W / Count;
			const float Altitude = Rng.F();
			const float BaseZ = Lerp(600.f, 820.f, Altitude) + (Altitude > 0.85f ? Rng.Range(0.f, 300.f) : 0.f);
			const float Size = Lerp(0.45f, 1.05f, Altitude) * Rng.Range(0.75f, 1.25f);
			const float Width = C.T(320.f * Size);
			const float Height = Width * Rng.Range(0.3f, 0.42f);
			PaintCumulus(C, Rng, Wobble, CX, C.YOf(BaseZ), Width, Height, Lerp(0.72f, 0.96f, Altitude), Altitude);
		}
	}

	std::vector<float> MountainProfile(int32_t W, uint32_t Seed, float BaseZ, float Amp, int32_t Cells, float TopLimit)
	{
		return MakeProfile(W, [&](float U)
		{
			float Sum = 0.f;
			float A = 1.f;
			float Norm = 0.f;
			int32_t Period = Cells;
			for (int32_t Octave = 0; Octave < 5; ++Octave)
			{
				const float N = Noise1(U * Period, Period, Seed + Octave * 7919U);
				const float Ridge = 1.f - std::abs(Signed(N));
				Sum += A * Ridge * Ridge;
				Norm += A;
				A *= 0.48f;
				Period *= 2;
			}
			const float Massif = 0.25f + 0.75f * Fbm1(U, 3, 2, Seed ^ 0xABCDu);
			return std::min(TopLimit, BaseZ + Amp * Massif * (Sum / Norm));
		});
	}

	void PaintMountainRange(FCanvas& C, const std::vector<float>& Ridge, const FRGB& Lit, const FRGB& Shade, float Haze, float SnowZ, uint32_t Seed)
	{
		const FNoiseField Warp(C.T(260.f), C.T(260.f), C.W, 2, Seed ^ 0x11u);
		const FNoiseField Detail(C.T(18.f), C.T(10.f), C.W, 3, Seed ^ 0x12u);
		const FNoiseField Snow(C.T(36.f), C.T(12.f), C.W, 3, Seed ^ 0x13u);
		const float Step = 3.f;
		FillBelowProfile(C, Ridge, [&](int32_t X, int32_t Y, float Depth, float&)
		{
			const float SX = X + 0.5f + Signed(Warp(static_cast<float>(X), static_cast<float>(Y))) * C.T(Depth) * 0.9f;
			const float Slope = (SampleProfile(Ridge, SX + Step) - SampleProfile(Ridge, SX - Step)) / (2.f * Step / C.D);
			const float Light = SmoothStep(-0.3f, 0.3f, Slope);
			FRGB Col = Mix(Shade, Lit, Light);
			Col = Mul(Col, 0.92f + 0.16f * Detail(static_cast<float>(X), static_cast<float>(Y)));
			const float Z = C.ZOf(Y + 0.5f);
			const float Line = SnowZ + Signed(Snow(static_cast<float>(X), static_cast<float>(Y))) * 45.f;
			const float SnowAmt = SmoothStep(Line - 5.f, Line + 6.f, Z);
			Col = Mix(Col, Mix(FRGB{0.74f, 0.8f, 0.92f}, FRGB{0.98f, 0.98f, 1.f}, Light), SnowAmt);
			const float Mist = Haze + (1.f - Haze) * 0.8f * SmoothStep(560.f, 400.f, Z);
			return Mix(Col, HazeColor, Mist);
		});
	}

	void PaintMountains(FCanvas& C, uint32_t Seed)
	{
		const float TopLimit = C.TopZ - 6.f;
		const std::vector<float> Back = MountainProfile(C.W, Seed ^ 0x1111u, 470.f, 560.f, 5, TopLimit);
		const std::vector<float> Front = MountainProfile(C.W, Seed ^ 0x2222u, 445.f, 300.f, 8, TopLimit);
		PaintMountainRange(C, Back, FRGB{0.68f, 0.72f, 0.87f}, FRGB{0.45f, 0.51f, 0.71f}, 0.38f, 615.f, Seed ^ 0x31u);
		PaintMountainRange(C, Front, FRGB{0.57f, 0.65f, 0.79f}, FRGB{0.35f, 0.44f, 0.63f}, 0.26f, 625.f, Seed ^ 0x32u);
	}

	void PaintFarHills(FCanvas& C, uint32_t Seed)
	{
		FRng Rng(Seed, 21);
		const int32_t W = C.W;
		const std::vector<float> Back = MakeProfile(W, [&](float U)
		{
			return 508.f + 26.f * Signed(Fbm1(U, 4, 3, Seed ^ 0x41u)) + 9.f * Signed(Fbm1(U, 19, 2, Seed ^ 0x42u));
		});
		const std::vector<float> Front = MakeProfile(W, [&](float U)
		{
			return 466.f + 24.f * Signed(Fbm1(U, 5, 3, Seed ^ 0x43u)) + 7.f * Signed(Fbm1(U, 23, 2, Seed ^ 0x44u));
		});
		const FNoiseField Patches(C.T(80.f), C.T(16.f), W, 1, Seed ^ 0x45u);
		const FNoiseField Mottle(C.T(30.f), C.T(10.f), W, 2, Seed ^ 0x46u);

		auto Mist = [](float Z, float Base) { return Base + (1.f - Base) * 0.65f * SmoothStep(445.f, 340.f, Z); };

		auto PaintHill = [&](const std::vector<float>& Ridge, const FRGB& Grass, float Haze)
		{
			FillBelowProfile(C, Ridge, [&](int32_t X, int32_t Y, float Depth, float&)
			{
				const float Patch = std::floor(Patches(static_cast<float>(X), Depth * 1.6f) * 5.f) / 5.f;
				FRGB Col = Mul(Grass, 0.9f + 0.18f * Patch);
				Col = Mul(Col, 0.95f + 0.1f * Mottle(static_cast<float>(X), static_cast<float>(Y)));
				Col = Mix(Col, Lighten(Grass, 0.25f), SmoothStep(4.f, 0.f, Depth) * 0.5f);
				return Mix(Col, HazeColor, Mist(C.ZOf(Y + 0.5f), Haze));
			});
		};

		auto Clumps = [&](const std::vector<float>& Ridge, int32_t Count, const FRGB& Leaf, float Haze)
		{
			for (int32_t I = 0; I < Count; ++I)
			{
				const float X = Rng.Range(0.f, static_cast<float>(W));
				const float Z = SampleProfile(Ridge, X) - Rng.Range(0.f, 1.f) * Rng.Range(0.f, 70.f) + 1.5f;
				const FTint Tint{HazeColor, Mist(Z, Haze)};
				const int32_t Trees = Rng.IRange(2, 7);
				for (int32_t T = 0; T < Trees; ++T)
				{
					const float TX = X + Rng.Range(-1.f, 1.f) * C.T(10.f);
					const float R = C.T(Rng.Range(2.5f, 5.5f));
					const float TY = C.YOf(Z) - R * 0.7f + Rng.Range(-1.f, 1.f);
					FillCircle(C, TX, TY, R, Tint(Mul(Leaf, 0.8f)));
					FillCircle(C, TX - R * 0.3f, TY - R * 0.3f, R * 0.55f, Tint(Mul(Leaf, 1.2f)), 0.8f);
				}
			}
		};

		PaintHill(Back, FRGB{0.52f, 0.66f, 0.6f}, 0.5f);
		Clumps(Back, 60, FRGB{0.32f, 0.47f, 0.42f}, 0.5f);
		PaintHill(Front, FRGB{0.47f, 0.64f, 0.47f}, 0.34f);
		Clumps(Front, 90, FRGB{0.27f, 0.44f, 0.33f}, 0.34f);

		// Rows of poplars.
		for (int32_t Row = 0; Row < 6; ++Row)
		{
			float X = Rng.Range(0.f, static_cast<float>(W));
			const int32_t Count = Rng.IRange(4, 10);
			const float Drop = Rng.Range(4.f, 40.f);
			for (int32_t I = 0; I < Count; ++I)
			{
				const float Z = SampleProfile(Front, X) - Drop;
				DrawPoplar(C, X, C.YOf(Z), C.T(Rng.Range(14.f, 19.f)), FRGB{0.27f, 0.42f, 0.3f}, FTint{HazeColor, Mist(Z, 0.36f)});
				X += C.T(Rng.Range(6.f, 9.f));
			}
		}

		// A few tiny hamlets with a church spire.
		const FHouseStyle Cottage{FRGB{0.95f, 0.91f, 0.82f}, FRGB{0.74f, 0.4f, 0.3f}, false, false};
		for (int32_t Village = 0; Village < 3; ++Village)
		{
			const float VX = (Village + Rng.Range(0.2f, 0.8f)) * W / 3.f;
			const float Drop = Rng.Range(10.f, 35.f);
			const float ChurchSlot = Rng.Range(-20.f, 20.f);
			const float ChurchZ = SampleProfile(Front, VX + ChurchSlot) - Drop;
			DrawChurch(C, VX + ChurchSlot, C.YOf(ChurchZ), C.T(16.f), FTint{HazeColor, Mist(ChurchZ, 0.32f)}, false);
			const int32_t Houses = Rng.IRange(4, 8);
			for (int32_t I = 0; I < Houses; ++I)
			{
				const float HX = VX + Rng.Range(-50.f, 50.f);
				const float HZ = SampleProfile(Front, HX) - Drop - Rng.Range(-4.f, 10.f);
				DrawHouse(C, HX, C.YOf(HZ), C.T(Rng.Range(8.f, 12.f)), C.T(Rng.Range(4.f, 6.f)), Cottage, FTint{HazeColor, Mist(HZ, 0.32f)}, false);
			}
		}
	}

	enum class EField : int32_t
	{
		Wheat,
		YoungCrop,
		Pasture,
		Plowed,
		Rapeseed,
		Lavender,
		Stubble,
		Sunflower
	};

	struct FFieldLook
	{
		FRGB Base;
		FRGB Row;
		float RowAmount;
		float RowSpacing;
		float Mottle;
	};

	FFieldLook GetFieldLook(EField Field)
	{
		switch (Field)
		{
		case EField::Wheat: return FFieldLook{FRGB{0.91f, 0.78f, 0.4f}, FRGB{0.8f, 0.63f, 0.28f}, 0.35f, 5.f, 0.08f};
		case EField::YoungCrop: return FFieldLook{FRGB{0.6f, 0.77f, 0.33f}, FRGB{0.44f, 0.6f, 0.24f}, 0.5f, 4.f, 0.05f};
		case EField::Pasture: return FFieldLook{FRGB{0.45f, 0.67f, 0.28f}, FRGB{0.45f, 0.67f, 0.28f}, 0.f, 4.f, 0.13f};
		case EField::Plowed: return FFieldLook{FRGB{0.6f, 0.45f, 0.29f}, FRGB{0.41f, 0.3f, 0.19f}, 0.7f, 3.5f, 0.06f};
		case EField::Rapeseed: return FFieldLook{FRGB{0.98f, 0.88f, 0.26f}, FRGB{0.85f, 0.75f, 0.18f}, 0.25f, 5.f, 0.06f};
		case EField::Lavender: return FFieldLook{FRGB{0.66f, 0.55f, 0.82f}, FRGB{0.42f, 0.52f, 0.32f}, 0.55f, 4.5f, 0.05f};
		case EField::Stubble: return FFieldLook{FRGB{0.88f, 0.81f, 0.56f}, FRGB{0.76f, 0.67f, 0.42f}, 0.4f, 6.f, 0.06f};
		default: return FFieldLook{FRGB{0.97f, 0.79f, 0.16f}, FRGB{0.5f, 0.42f, 0.14f}, 0.3f, 3.f, 0.16f};
		}
	}

	EField PickField(uint32_t H)
	{
		const float V = ToUnit(H);
		if (V < 0.2f) return EField::Wheat;
		if (V < 0.37f) return EField::YoungCrop;
		if (V < 0.55f) return EField::Pasture;
		if (V < 0.67f) return EField::Plowed;
		if (V < 0.75f) return EField::Rapeseed;
		if (V < 0.81f) return EField::Lavender;
		if (V < 0.92f) return EField::Stubble;
		return EField::Sunflower;
	}

	void PaintFarmland(FCanvas& C, uint32_t Seed)
	{
		FRng Rng(Seed, 31);
		const int32_t W = C.W;
		const std::vector<float> Ridge = MakeProfile(W, [&](float U)
		{
			const float Z = 396.f + 44.f * Signed(Fbm1(U, 3, 2, Seed ^ 0x51u)) + 14.f * Signed(Fbm1(U, 17, 2, Seed ^ 0x52u));
			return std::min(448.f, std::max(350.f, Z));
		});

		// Field bands follow the hill's contour; the bands get taller towards the viewer.
		static const float Bounds[] = {0.f, 10.f, 23.f, 40.f, 62.f, 90.f, 124.f, 165.f, 214.f, 272.f, 340.f, 420.f, 520.f, 640.f};
		const int32_t NumBands = static_cast<int32_t>(sizeof(Bounds) / sizeof(Bounds[0])) - 1;
		struct FCut
		{
			float X;
			float Slant;
			bool bHedge;
		};
		std::vector<std::vector<FCut>> Cuts(static_cast<size_t>(NumBands));
		for (int32_t Band = 0; Band < NumBands; ++Band)
		{
			float X = Rng.Range(0.f, 150.f);
			const float Wide = Lerp(1.f, 1.6f, static_cast<float>(Band) / NumBands);
			while (X < W - 60.f)
			{
				Cuts[static_cast<size_t>(Band)].push_back(FCut{X, Rng.Range(-0.8f, 0.8f), Rng.Chance(0.75f)});
				X += C.T(Rng.Range(130.f, 380.f) * Wide);
			}
		}

		const FNoiseField Mottle(C.T(22.f), C.T(9.f), W, 3, Seed ^ 0x53u);
		const FNoiseField Grain(C.T(3.f), C.T(2.f), W, 1, Seed ^ 0x54u);
		const FNoiseField HedgeBump(C.T(6.f), C.T(4.f), W, 2, Seed ^ 0x55u);
		auto Wobble = [&](float X) { return 5.f * Signed(Fbm1((X + 0.5f) / W, 37, 2, Seed ^ 0x56u)); };
		const FRGB Hedge{0.22f, 0.38f, 0.17f};

		FillBelowProfile(C, Ridge, [&](int32_t X, int32_t Y, float Depth, float&)
		{
			const float D = Depth + Wobble(static_cast<float>(X));
			int32_t Band = 0;
			while (Band < NumBands - 1 && D >= Bounds[Band + 1])
			{
				++Band;
			}
			const float InBand = D - Bounds[Band];
			const std::vector<FCut>& BandCuts = Cuts[static_cast<size_t>(Band)];

			// The field is the segment that starts at the nearest cut to the left.
			int32_t Segment = 0;
			float LeftDist = 1e9f;
			float RightDist = 1e9f;
			bool bLeftHedge = false;
			bool bRightHedge = false;
			for (int32_t I = 0; I < static_cast<int32_t>(BandCuts.size()); ++I)
			{
				const float CutX = BandCuts[static_cast<size_t>(I)].X + BandCuts[static_cast<size_t>(I)].Slant * C.T(InBand);
				float ToLeft = std::fmod(X + 0.5f - CutX, static_cast<float>(W));
				ToLeft = ToLeft < 0.f ? ToLeft + W : ToLeft;
				const float ToRight = W - ToLeft;
				if (ToLeft < LeftDist)
				{
					LeftDist = ToLeft;
					Segment = I;
					bLeftHedge = BandCuts[static_cast<size_t>(I)].bHedge;
				}
				if (ToRight < RightDist)
				{
					RightDist = ToRight;
					bRightHedge = BandCuts[static_cast<size_t>(I)].bHedge;
				}
			}

			const uint32_t FieldHash = Hash3(Band, Segment, Seed ^ 0x57u);
			const FFieldLook Look = GetFieldLook(PickField(FieldHash));
			const float Tone = 0.94f + 0.12f * ToUnit(HashU(FieldHash));
			const bool bContour = (FieldHash & 3u) != 0u;
			const float Angle = (ToUnit(HashU(FieldHash ^ 0x9u)) - 0.5f) * 2.4f;
			const float RowCoord = bContour ? InBand / (Look.RowSpacing * (0.6f + 0.02f * D)) : (X / C.D * std::cos(Angle) + InBand * 3.f * std::sin(Angle)) / Look.RowSpacing;
			const float Rows = SmoothStep(0.25f, 0.85f, 0.5f + 0.5f * std::sin(Tau * RowCoord));
			FRGB Col = Mul(Mix(Look.Base, Look.Row, Look.RowAmount * Rows), Tone);
			Col = Mul(Col, 1.f - Look.Mottle + 2.f * Look.Mottle * Mottle(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.97f + 0.06f * Grain(static_cast<float>(X), static_cast<float>(Y)));

			// Hedgerows along the contour and between fields, with a soft shadow under them.
			const float HedgeHalf = (1.1f + D * 0.012f) * (0.6f + 0.8f * HedgeBump(static_cast<float>(X), static_cast<float>(Y)));
			const float SideHalf = 0.7f + D * 0.008f;
			if (Band > 0 && InBand < HedgeHalf)
			{
				Col = Mul(Hedge, 0.85f + 0.3f * HedgeBump(X * 2.f, Y * 2.f));
			}
			else if ((bLeftHedge && LeftDist < C.T(SideHalf)) || (bRightHedge && RightDist < C.T(SideHalf)))
			{
				Col = Mul(Hedge, 0.9f);
			}
			else if (Band > 0 && InBand < HedgeHalf + 2.f + D * 0.01f)
			{
				Col = Mul(Col, 0.82f);
			}
			Col = Mix(Col, FRGB{0.6f, 0.66f, 0.4f}, 0.14f);
			const float Haze = 0.1f + 0.26f * SmoothStep(200.f, 0.f, Depth);
			return Mix(Col, HazeColor, Haze);
		});

		auto TintAt = [&](float Depth) { return FTint{HazeColor, 0.1f + 0.26f * SmoothStep(200.f, 0.f, Depth)}; };
		auto GroundY = [&](float X, float Depth) { return C.YOf(SampleProfile(Ridge, X) - Depth); };

		FDrawList List;

		// Trees dotted along the hedgerows.
		for (int32_t Band = 1; Band < 9; ++Band)
		{
			float X = Rng.Range(0.f, 80.f);
			while (X < W)
			{
				const float Depth = Bounds[Band] - Wobble(X);
				const float R = C.T(3.f + Depth * 0.035f) * Rng.Range(0.8f, 1.25f);
				const uint32_t TreeSeed = Rng.Next();
				const float TX = X;
				List.Add(Depth, [&C, TreeSeed, TX, Depth, R, &GroundY, &TintAt]()
				{
					FRng TreeRng(TreeSeed, 1);
					DrawRoundTree(C, TreeRng, TX, GroundY(TX, Depth) + 1.f, R, R * 0.5f, FRGB{0.3f, 0.5f, 0.22f}, TintAt(Depth), true);
				});
				X += C.T(Rng.Range(40.f, 260.f));
			}
		}

		// Round bales in some of the nearer fields.
		for (int32_t I = 0; I < 5; ++I)
		{
			const float X = Rng.Range(0.f, static_cast<float>(W));
			const float Depth = Rng.Range(140.f, 330.f);
			const int32_t Bales = Rng.IRange(3, 7);
			for (int32_t B = 0; B < Bales; ++B)
			{
				const float BX = X + Rng.Range(-60.f, 60.f);
				const float BD = Depth + Rng.Range(-20.f, 20.f);
				const float R = C.T(3.5f + BD * 0.012f);
				List.Add(BD, [&C, BX, BD, R, &GroundY, &TintAt]() { DrawHayBale(C, BX, GroundY(BX, BD), R, TintAt(BD)); });
			}
		}

		// Landmarks on the crest, one per slot.
		enum class ESlot : int32_t { Windmill, Church, Farm, Poplars, Trees, Silos, Empty };
		const ESlot Slots[] = {ESlot::Windmill, ESlot::Trees, ESlot::Farm, ESlot::Poplars, ESlot::Trees, ESlot::Church, ESlot::Empty, ESlot::Trees,
			ESlot::Silos, ESlot::Poplars, ESlot::Trees, ESlot::Farm, ESlot::Empty, ESlot::Trees};
		const int32_t NumSlots = static_cast<int32_t>(sizeof(Slots) / sizeof(Slots[0]));
		const float SlotW = static_cast<float>(W) / NumSlots;
		const FHouseStyle Farmhouse{FRGB{0.96f, 0.92f, 0.84f}, FRGB{0.72f, 0.33f, 0.24f}, true, false};
		const FHouseStyle Barn{FRGB{0.68f, 0.2f, 0.16f}, FRGB{0.33f, 0.3f, 0.3f}, false, true};
		for (int32_t Slot = 0; Slot < NumSlots; ++Slot)
		{
			const float X = (Slot + Rng.Range(0.3f, 0.7f)) * SlotW;
			const uint32_t ItemSeed = Rng.Next();
			switch (Slots[Slot])
			{
			case ESlot::Windmill:
			{
				const float H = C.T(62.f);
				const float Base = C.YOf(MinProfile(Ridge, X - H * 0.2f, X + H * 0.2f) - 4.f);
				const float Angle = Rng.Range(0.f, Tau);
				List.Add(4.f, [&C, X, Base, H, Angle, &TintAt]() { DrawWindmill(C, X, Base, H, Angle, TintAt(4.f), true); });
				break;
			}
			case ESlot::Church:
			{
				const float S = C.T(48.f);
				const float Base = C.YOf(MinProfile(Ridge, X - S * 0.5f, X + S * 0.8f) - 4.f);
				List.Add(4.f, [&C, X, Base, S, &TintAt]() { DrawChurch(C, X, Base, S, TintAt(4.f), true); });
				for (int32_t I = 0; I < 4; ++I)
				{
					const float HX = X + C.T(Rng.Range(50.f, 120.f)) * (Rng.Chance(0.5f) ? 1.f : -1.f);
					const float HW = C.T(Rng.Range(22.f, 32.f));
					const float HBase = C.YOf(MinProfile(Ridge, HX - HW * 0.5f, HX + HW * 0.5f) - Rng.Range(4.f, 14.f));
					List.Add(6.f, [&C, HX, HBase, HW, Farmhouse, &TintAt]() { DrawHouse(C, HX, HBase, HW, HW * 0.48f, Farmhouse, TintAt(6.f), true); });
				}
				break;
			}
			case ESlot::Farm:
			{
				const float HW = C.T(Rng.Range(32.f, 40.f));
				const float Base = C.YOf(MinProfile(Ridge, X - HW, X + HW * 1.6f) - 6.f);
				List.Add(6.f, [&C, X, Base, HW, Farmhouse, Barn, &TintAt]()
				{
					DrawHouse(C, X + HW * 1.15f, Base + 1.f, HW * 1.25f, HW * 0.62f, Barn, TintAt(6.f), true);
					DrawHouse(C, X, Base, HW, HW * 0.48f, Farmhouse, TintAt(6.f), true);
				});
				List.Add(3.f, [&C, ItemSeed, X, Base, HW, &TintAt]()
				{
					FRng TreeRng(ItemSeed, 2);
					DrawRoundTree(C, TreeRng, X - HW * 0.9f, Base, HW * 0.5f, HW * 0.35f, FRGB{0.3f, 0.5f, 0.21f}, TintAt(3.f), true);
				});
				break;
			}
			case ESlot::Silos:
			{
				const float SW = C.T(10.f);
				const float Base = C.YOf(MinProfile(Ridge, X - SW * 3.f, X + SW * 3.f) - 5.f);
				List.Add(5.f, [&C, X, Base, SW, Barn, &TintAt]()
				{
					DrawHouse(C, X + SW * 3.2f, Base + 1.f, SW * 4.2f, SW * 2.1f, Barn, TintAt(5.f), true);
					DrawSilo(C, X, Base, SW, SW * 3.6f, TintAt(5.f), true);
					DrawSilo(C, X + SW * 1.15f, Base, SW * 0.9f, SW * 3.f, TintAt(5.f), false);
				});
				break;
			}
			case ESlot::Poplars:
			{
				const int32_t Count = Rng.IRange(5, 9);
				for (int32_t I = 0; I < Count; ++I)
				{
					const float PX = X + (I - Count * 0.5f) * C.T(Rng.Range(11.f, 14.f));
					const float H = C.T(Rng.Range(38.f, 55.f));
					const float Base = C.YOf(SampleProfile(Ridge, PX) - 3.f);
					List.Add(2.f, [&C, PX, Base, H, &TintAt]() { DrawPoplar(C, PX, Base, H, FRGB{0.24f, 0.42f, 0.2f}, TintAt(2.f)); });
				}
				break;
			}
			case ESlot::Trees:
			{
				const int32_t Count = Rng.IRange(2, 5);
				for (int32_t I = 0; I < Count; ++I)
				{
					const float TX = X + Rng.Range(-0.35f, 0.35f) * SlotW;
					const float R = C.T(Rng.Range(9.f, 16.f));
					const float Drop = Rng.Range(1.f, 10.f);
					const float Base = C.YOf(SampleProfile(Ridge, TX) - Drop);
					const bool bConifer = Rng.Chance(0.2f);
					const uint32_t TreeSeed = Rng.Next();
					List.Add(Drop, [&C, TX, Base, R, Drop, bConifer, TreeSeed, &TintAt]()
					{
						if (bConifer)
						{
							DrawConifer(C, TX, Base, R * 3.2f, FRGB{0.2f, 0.38f, 0.24f}, TintAt(Drop));
						}
						else
						{
							FRng TreeRng(TreeSeed, 3);
							DrawRoundTree(C, TreeRng, TX, Base, R, R * 0.7f, FRGB{0.31f, 0.52f, 0.22f}, TintAt(Drop), true);
						}
					});
				}
				break;
			}
			default:
				break;
			}
		}
		List.Flush();
	}

	void PaintMeadow(FCanvas& C, uint32_t Seed)
	{
		FRng Rng(Seed, 41);
		const int32_t W = C.W;
		const std::vector<float> Ridge = MakeProfile(W, [&](float U)
		{
			const float Z = 152.f + 52.f * Signed(Fbm1(U, 3, 2, Seed ^ 0x61u)) + 16.f * Signed(Fbm1(U, 16, 2, Seed ^ 0x62u));
			return std::min(215.f, std::max(92.f, Z));
		});
		const FNoiseField Big(C.T(170.f), C.T(60.f), W, 3, Seed ^ 0x63u);
		const FNoiseField Medium(C.T(26.f), C.T(12.f), W, 2, Seed ^ 0x64u);
		const FNoiseField Blades(C.T(2.5f), C.T(9.f), W, 2, Seed ^ 0x65u);
		const FRGB Light{0.62f, 0.8f, 0.34f};
		const FRGB Mid{0.43f, 0.67f, 0.24f};
		const FRGB Deep{0.31f, 0.54f, 0.19f};

		FillBelowProfile(C, Ridge, [&](int32_t X, int32_t Y, float Depth, float&)
		{
			FRGB Col = Mix(Light, Mid, SmoothStep(0.f, 320.f, Depth));
			Col = Mix(Col, Deep, SmoothStep(320.f, 900.f, Depth) * 0.8f);
			Col = Mul(Col, 0.86f + 0.28f * Big(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.95f + 0.1f * Medium(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.96f + 0.08f * Blades(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mix(Col, Lighten(Light, 0.2f), SmoothStep(5.f, 0.f, Depth) * 0.5f);
			return Mix(Col, HazeColor, 0.1f * SmoothStep(120.f, 0.f, Depth));
		});

		auto GroundY = [&](float X, float Depth) { return C.YOf(SampleProfile(Ridge, X) - Depth); };
		auto TintAt = [](float Depth) { return FTint{HazeColor, 0.1f * SmoothStep(120.f, 0.f, Depth)}; };
		auto Nearness = [](float Depth) { return 1.f + Depth * 0.0045f; };

		// A mown hay field on the slope: bounded by contour lines top and bottom, slanted sides.
		const float BaleX = Rng.Range(0.f, static_cast<float>(W));
		const float FieldTop = Rng.Range(110.f, 140.f);
		const float FieldBottom = FieldTop + Rng.Range(90.f, 120.f);
		const float FieldHalf = C.T(Rng.Range(200.f, 260.f));
		{
			const float Slant = Rng.Range(-0.5f, 0.5f);
			const float RowAngle = Rng.Range(0.3f, 1.1f);
			const FRGB Stubble{0.86f, 0.8f, 0.5f};
			const float Y0 = C.YOf(400.f);
			ForBox(C, BaleX - FieldHalf - C.T(80.f), Y0, BaleX + FieldHalf + C.T(80.f), static_cast<float>(C.H), [&](int32_t X, int32_t Y, float SX, float SY)
			{
				const float Depth = SampleProfile(Ridge, SX) - C.ZOf(SY);
				const float Along = Clamp01((Depth - FieldTop) / (FieldBottom - FieldTop));
				const float Left = BaleX - FieldHalf + Slant * C.T(Depth - FieldTop);
				const float Right = BaleX + FieldHalf + Slant * C.T(Depth - FieldTop);
				const float Cov = Clamp01(Depth - FieldTop + 0.5f) * Clamp01(FieldBottom - Depth + 0.5f) * Clamp01(SX - Left + 0.5f) * Clamp01(Right - SX + 0.5f);
				if (Cov <= 0.f)
				{
					return;
				}
				const float Rows = 0.5f + 0.5f * std::sin((SX * std::cos(RowAngle) + C.T(Depth) * 2.5f * std::sin(RowAngle)) / C.T(3.5f + Along * 3.f));
				C.Blend(X, Y, Mul(Stubble, 0.9f + 0.1f * Rows), Cov);
			});
		}

		FDrawList List;
		for (int32_t I = 0; I < 8; ++I)
		{
			const float BD = Rng.Range(FieldTop + 15.f, FieldBottom - 5.f);
			const float BX = BaleX + Rng.Range(-0.8f, 0.8f) * FieldHalf;
			const float R = C.T(8.f) * Nearness(BD);
			List.Add(BD, [&C, BX, BD, R, &GroundY, &TintAt]() { DrawHayBale(C, BX, GroundY(BX, BD), R, TintAt(BD)); });
		}

		// A hedgerow of bushes along the crest, with gaps, separates the meadow from the fields behind.
		for (float X = 0.f; X < W; X += C.T(9.f))
		{
			if (Fbm1((X + 0.5f) / W, 9, 2, Seed ^ 0x69u) < 0.4f)
			{
				continue;
			}
			const float Depth = Rng.Range(1.f, 5.f);
			const float R = C.T(Rng.Range(7.f, 13.f));
			const uint32_t BushSeed = Rng.Next();
			List.Add(Depth, [&C, X, Depth, R, BushSeed, &GroundY, &TintAt]()
			{
				FRng BushRng(BushSeed, 10);
				DrawCanopy(C, BushRng, X, GroundY(X, Depth) - R * 0.55f, R, FRGB{0.27f, 0.47f, 0.19f}, TintAt(Depth));
			});
		}

		// Dry-stone wall winding across the slope.
		{
			const float WallBase = Rng.Range(220.f, 260.f);
			const FRGB Stone{0.66f, 0.64f, 0.58f};
			for (float X = 0.f; X < W; X += C.T(4.f))
			{
				const float U = (X + 0.5f) / W;
				if (Fbm1(U, 6, 1, Seed ^ 0x67u) < 0.45f)
				{
					continue;
				}
				const float Depth = WallBase + 30.f * Signed(Fbm1(U, 2, 2, Seed ^ 0x68u));
				const float Base = GroundY(X, Depth);
				const float S = Nearness(Depth);
				const uint32_t StoneSeed = Rng.Next();
				List.Add(Depth, [&C, X, Base, S, Stone, StoneSeed]()
				{
					FRng StoneRng(StoneSeed, 4);
					FillRect(C, X - 0.5f, Base - C.T(9.f) * S, X + C.T(4.f) + 0.5f, Base, Mul(Stone, 0.45f));
					FillRect(C, X - 0.5f, Base, X + C.T(4.f) + 0.5f, Base + C.T(2.5f) * S, ShadowInk, 0.2f);
					for (int32_t Course = 0; Course < 3; ++Course)
					{
						const float SY = Base - (Course * 3.f + 1.8f) * C.T(1.f) * S;
						const float SX = X + StoneRng.Range(0.f, C.T(4.f));
						const FRGB Tone = Mul(Stone, StoneRng.Range(0.82f, 1.1f));
						FillEllipse(C, SX, SY, C.T(2.6f) * S, C.T(1.7f) * S, Tone);
						FillEllipse(C, SX - C.T(0.7f) * S, SY - C.T(0.6f) * S, C.T(1.2f) * S, C.T(0.7f) * S, Lighten(Tone, 0.25f), 0.7f);
					}
				});
			}
		}

		// The farm: house, barn and silo with a track running down the hill.
		const float FarmX = std::fmod(BaleX + W * 0.5f, static_cast<float>(W));
		{
			const float FarmDepth = 34.f;
			const float HouseW = C.T(92.f);
			const float Base = C.YOf(MinProfile(Ridge, FarmX - HouseW * 0.6f, FarmX + HouseW * 2.3f) - FarmDepth);
			const FHouseStyle Farmhouse{FRGB{0.97f, 0.93f, 0.84f}, FRGB{0.74f, 0.32f, 0.22f}, true, false};
			const FHouseStyle Barn{FRGB{0.7f, 0.19f, 0.15f}, FRGB{0.35f, 0.32f, 0.33f}, false, true};

			// Track: quadratic curve from the farmyard to the bottom of the slope.
			const float P0X = FarmX + HouseW * 0.6f;
			const float P0D = FarmDepth + 4.f;
			const float P1X = FarmX + HouseW * 2.6f;
			const float P1D = 220.f;
			const float P2X = FarmX + HouseW * 0.2f;
			const float P2D = 520.f;
			for (int32_t Pass = 0; Pass < 3; ++Pass)
			{
				float PrevX = P0X;
				float PrevY = GroundY(P0X, P0D);
				for (int32_t I = 1; I <= 48; ++I)
				{
					const float T = I / 48.f;
					const float A = (1.f - T) * (1.f - T);
					const float B = 2.f * (1.f - T) * T;
					const float CT = T * T;
					const float PX = A * P0X + B * P1X + CT * P2X;
					const float PD = A * P0D + B * P1D + CT * P2D;
					const float PY = GroundY(PX, PD);
					const float R = C.T(4.f + PD * 0.03f);
					if (Pass == 0)
					{
						FillCapsule(C, PrevX, PrevY, PX, PY, R + 1.5f, R + 1.5f, FRGB{0.5f, 0.45f, 0.3f}, 0.5f);
					}
					else if (Pass == 1)
					{
						FillCapsule(C, PrevX, PrevY, PX, PY, R, R, FRGB{0.8f, 0.7f, 0.5f});
					}
					else
					{
						FillCapsule(C, PrevX, PrevY, PX, PY, R * 0.16f, R * 0.16f, FRGB{0.5f, 0.66f, 0.3f}, 0.9f);
					}
					PrevX = PX;
					PrevY = PY;
				}
			}

			List.Add(FarmDepth, [&C, Base, HouseW, Farmhouse, Barn, &TintAt, FarmX, FarmDepth]()
			{
				DrawSilo(C, FarmX + HouseW * 2.55f, Base, HouseW * 0.22f, HouseW * 0.85f, TintAt(FarmDepth), true);
				DrawHouse(C, FarmX + HouseW * 1.55f, Base + 1.f, HouseW * 1.15f, HouseW * 0.6f, Barn, TintAt(FarmDepth), true);
				DrawHouse(C, FarmX, Base, HouseW, HouseW * 0.46f, Farmhouse, TintAt(FarmDepth), true);
			});
			for (int32_t I = 0; I < 2; ++I)
			{
				const float TX = FarmX - HouseW * (0.75f + 0.45f * I);
				const float R = C.T(Rng.Range(30.f, 40.f));
				const uint32_t TreeSeed = Rng.Next();
				List.Add(FarmDepth - 1.f, [&C, TX, Base, R, TreeSeed, &TintAt, FarmDepth]()
				{
					FRng TreeRng(TreeSeed, 5);
					DrawRoundTree(C, TreeRng, TX, Base, R, R * 0.8f, FRGB{0.33f, 0.55f, 0.22f}, TintAt(FarmDepth), true);
				});
			}
		}

		// Orchard rows on the slope.
		{
			const float OrchardX = std::fmod(FarmX + W * 0.25f + Rng.Range(-100.f, 100.f), static_cast<float>(W));
			const float RowDepths[] = {70.f, 98.f, 132.f};
			for (int32_t Row = 0; Row < 3; ++Row)
			{
				const float Depth = RowDepths[Row];
				const float S = Nearness(Depth);
				for (int32_t I = 0; I < 9; ++I)
				{
					const float TX = OrchardX + (I - 4) * C.T(34.f) * S + Row * C.T(12.f);
					const float R = C.T(10.f) * S * Rng.Range(0.9f, 1.1f);
					const uint32_t TreeSeed = Rng.Next();
					List.Add(Depth, [&C, TX, Depth, R, TreeSeed, &GroundY, &TintAt]()
					{
						FRng TreeRng(TreeSeed, 6);
						const float Base = GroundY(TX, Depth);
						DrawRoundTree(C, TreeRng, TX, Base, R, R * 0.6f, FRGB{0.36f, 0.58f, 0.23f}, TintAt(Depth), true);
						for (int32_t Fruit = 0; Fruit < 7; ++Fruit)
						{
							const float A = TreeRng.Range(0.f, Tau);
							const float Dist = TreeRng.Range(0.2f, 0.8f) * R;
							FillCircle(C, TX + std::cos(A) * Dist, Base - R * 0.6f - R * 0.55f + std::sin(A) * Dist * 0.8f, std::max(0.6f, R * 0.09f), FRGB{0.88f, 0.22f, 0.14f});
						}
					});
				}
			}
		}

		// Grazing sheep and cows.
		for (int32_t Herd = 0; Herd < 2; ++Herd)
		{
			const float HX = Rng.Range(0.f, static_cast<float>(W));
			const bool bSheep = Herd == 0;
			const int32_t Count = bSheep ? Rng.IRange(9, 14) : Rng.IRange(4, 6);
			for (int32_t I = 0; I < Count; ++I)
			{
				const float AX = HX + C.T(Rng.Range(-160.f, 160.f));
				const float AD = Rng.Range(150.f, 340.f);
				const float Size = C.T(bSheep ? 15.f : 24.f) * Nearness(AD);
				const bool bLeft = Rng.Chance(0.5f);
				const uint32_t AnimalSeed = Rng.Next();
				List.Add(AD, [&C, AX, AD, Size, bLeft, bSheep, AnimalSeed, &GroundY]()
				{
					FRng AnimalRng(AnimalSeed, 7);
					if (bSheep)
					{
						DrawSheep(C, AnimalRng, AX, GroundY(AX, AD), Size, bLeft, FTint{});
					}
					else
					{
						DrawCow(C, AnimalRng, AX, GroundY(AX, AD), Size, bLeft, FTint{});
					}
				});
			}
		}

		// Clumps of big trees on the crest, plus a few lone trees down the slope.
		for (int32_t Group = 0; Group < 9; ++Group)
		{
			const float GX = (Group + Rng.Range(0.2f, 0.8f)) * W / 9.f;
			if (std::abs(GX - FarmX) < C.T(160.f))
			{
				continue;
			}
			const int32_t Count = Rng.IRange(1, 4);
			for (int32_t I = 0; I < Count; ++I)
			{
				const float TX = GX + C.T(Rng.Range(-70.f, 70.f));
				const float Depth = Rng.Range(0.f, 22.f);
				const float R = C.T(Rng.Range(28.f, 44.f));
				const bool bConifer = Rng.Chance(0.25f);
				const uint32_t TreeSeed = Rng.Next();
				const FRGB Leaf = Rng.Chance(0.15f) ? FRGB{0.48f, 0.58f, 0.2f} : FRGB{0.3f, 0.52f, 0.2f};
				List.Add(Depth, [&C, TX, Depth, R, bConifer, TreeSeed, Leaf, &GroundY, &TintAt]()
				{
					const float Base = GroundY(TX, Depth);
					if (bConifer)
					{
						DrawGroundShadow(C, TX, Base, R * 1.1f, TintAt(Depth));
						DrawConifer(C, TX, Base, R * 3.4f, FRGB{0.18f, 0.37f, 0.22f}, TintAt(Depth));
					}
					else
					{
						FRng TreeRng(TreeSeed, 8);
						DrawRoundTree(C, TreeRng, TX, Base, R, R * 0.9f, Leaf, TintAt(Depth), true);
					}
				});
			}
		}
		for (int32_t I = 0; I < 3; ++I)
		{
			const float TX = Rng.Range(0.f, static_cast<float>(W));
			const float Depth = Rng.Range(170.f, 300.f);
			const float R = C.T(Rng.Range(44.f, 58.f)) * Nearness(Depth) * 0.85f;
			const uint32_t TreeSeed = Rng.Next();
			List.Add(Depth, [&C, TX, Depth, R, TreeSeed, &GroundY]()
			{
				FRng TreeRng(TreeSeed, 9);
				DrawRoundTree(C, TreeRng, TX, GroundY(TX, Depth), R, R * 0.85f, FRGB{0.3f, 0.53f, 0.2f}, FTint{}, true);
			});
		}
		List.Flush();
	}

	void PaintForeground(FCanvas& C, uint32_t Seed)
	{
		FRng Rng(Seed, 51);
		const int32_t W = C.W;
		const std::vector<float> Ridge = MakeProfile(W, [&](float U)
		{
			const float Z = -232.f + 20.f * Signed(Fbm1(U, 3, 2, Seed ^ 0x71u)) + 8.f * Signed(Fbm1(U, 19, 2, Seed ^ 0x72u));
			return std::min(-205.f, std::max(-262.f, Z));
		});
		const FNoiseField Big(C.T(240.f), C.T(110.f), W, 3, Seed ^ 0x73u);
		const FNoiseField Medium(C.T(40.f), C.T(22.f), W, 2, Seed ^ 0x74u);
		const FNoiseField Streak(C.T(3.f), C.T(16.f), W, 2, Seed ^ 0x75u);
		const FNoiseField Grain(C.T(1.5f), C.T(1.5f), W, 1, Seed ^ 0x76u);
		const FRGB TurfLight{0.56f, 0.79f, 0.29f};
		const FRGB TurfMid{0.39f, 0.65f, 0.2f};
		const FRGB TurfDeep{0.22f, 0.46f, 0.13f};

		FillBelowProfile(C, Ridge, [&](int32_t X, int32_t Y, float Depth, float&)
		{
			FRGB Col = Mix(TurfLight, TurfMid, SmoothStep(0.f, 260.f, Depth));
			Col = Mix(Col, TurfDeep, SmoothStep(260.f, 950.f, Depth));
			Col = Mul(Col, 0.86f + 0.26f * Big(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.94f + 0.12f * Medium(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.92f + 0.14f * Streak(static_cast<float>(X), static_cast<float>(Y)));
			Col = Mul(Col, 0.96f + 0.08f * Grain(static_cast<float>(X), static_cast<float>(Y)));
			return Col;
		});

		auto GroundY = [&](float X, float Depth) { return C.YOf(SampleProfile(Ridge, X) - Depth); };
		auto Nearness = [](float Depth) { return SmoothStep(0.f, 900.f, Depth); };
		auto GrassColor = [&](float Depth)
		{
			const FRGB Tones[] = {FRGB{0.62f, 0.83f, 0.33f}, FRGB{0.45f, 0.7f, 0.22f}, FRGB{0.3f, 0.55f, 0.16f}, FRGB{0.72f, 0.85f, 0.4f}, FRGB{0.25f, 0.47f, 0.14f}};
			FRGB Col = Tones[Rng.IRange(0, 4)];
			return Mix(Col, TurfDeep, SmoothStep(300.f, 900.f, Depth) * 0.5f);
		};

		// Scattered grass blades give the turf some texture.
		for (int32_t I = 0; I < 9000; ++I)
		{
			const float X = Rng.Range(0.f, static_cast<float>(W));
			const float Depth = Rng.Range(10.f, 1000.f);
			const float N = Nearness(Depth);
			const float Len = C.T(Lerp(5.f, 26.f, N)) * Rng.Range(0.7f, 1.3f);
			DrawBlade(C, X, GroundY(X, Depth), Len, Rng.Range(-0.45f, 0.45f) * Len, C.T(Lerp(0.5f, 1.3f, N)), GrassColor(Depth), Rng.Range(0.55f, 0.9f));
		}

		// Rocks half sunk in the grass.
		for (int32_t I = 0; I < 9; ++I)
		{
			const float X = Rng.Range(0.f, static_cast<float>(W));
			const float Depth = Rng.Range(120.f, 750.f);
			DrawRock(C, Rng, X, GroundY(X, Depth), C.T(Lerp(16.f, 64.f, Nearness(Depth))) * Rng.Range(0.8f, 1.2f));
		}

		// Tufts of taller grass with a little shadow at their base.
		for (int32_t Tuft = 0; Tuft < 240; ++Tuft)
		{
			const float X = Rng.Range(0.f, static_cast<float>(W));
			const float Depth = Rng.Range(40.f, 950.f);
			const float N = Nearness(Depth);
			const float Base = GroundY(X, Depth);
			const float Len = C.T(Lerp(12.f, 52.f, N));
			const float Spread = Len * 0.45f;
			DrawGroundShadow(C, X - Spread * 0.3f, Base, Spread * 1.6f, FTint{}, 0.18f);
			const int32_t Blades = Rng.IRange(9, 20);
			for (int32_t I = 0; I < Blades; ++I)
			{
				const float Offset = Rng.Range(-1.f, 1.f);
				const float BladeLen = Len * Rng.Range(0.55f, 1.1f) * (1.f - 0.35f * std::abs(Offset));
				DrawBlade(C, X + Offset * Spread, Base + Rng.Range(0.f, 2.f), BladeLen, (Offset * 0.6f + Rng.Range(-0.3f, 0.3f)) * BladeLen, C.T(Lerp(0.8f, 2.f, N)), GrassColor(Depth));
			}
		}

		// Wildflower clumps.
		for (int32_t Clump = 0; Clump < 170; ++Clump)
		{
			const EFlower Type = static_cast<EFlower>(Rng.IRange(0, static_cast<int32_t>(EFlower::Count) - 1));
			const float CX = Rng.Range(0.f, static_cast<float>(W));
			const float CD = Rng.Range(15.f, 900.f);
			const int32_t Count = Rng.IRange(5, 16);
			const float Spread = C.T(Lerp(22.f, 120.f, Nearness(CD)));
			for (int32_t I = 0; I < Count; ++I)
			{
				const float FX = CX + Rng.Range(-1.f, 1.f) * Spread;
				const float FD = std::max(4.f, CD + Rng.Range(-0.35f, 0.35f) * Spread / C.D);
				const float Size = C.T(Lerp(2.2f, 10.f, Nearness(FD))) * Rng.Range(0.8f, 1.2f);
				DrawFlower(C, Rng, Type, FX, GroundY(FX, FD) - Size * 1.6f, Size);
			}
		}

		// Post-and-rail fence just below the crest.
		{
			const float FenceDepth = 62.f;
			const int32_t Posts = 28;
			const float Spacing = static_cast<float>(W) / Posts;
			const float PostH = C.T(74.f);
			const float PostW = C.T(9.f);
			struct FPost
			{
				float X, Base, Top, Tilt;
			};
			std::vector<FPost> PostList;
			for (int32_t I = 0; I <= Posts; ++I)
			{
				FRng PostRng(Seed, 100 + static_cast<uint32_t>(I % Posts));
				const float X = I * Spacing + PostRng.Range(-0.1f, 0.1f) * Spacing;
				const float Base = GroundY(X, FenceDepth);
				const float H = PostH * PostRng.Range(0.95f, 1.05f);
				PostList.push_back(FPost{X, Base, Base - H, PostRng.Range(-0.05f, 0.05f)});
			}
			for (int32_t I = 0; I < Posts; ++I)
			{
				const FPost& P = PostList[static_cast<size_t>(I)];
				const float TopX = P.X + P.Tilt * PostH;
				DrawGroundShadow(C, P.X, P.Base, PostW * 2.f, FTint{}, 0.3f);
				FillPolygon(C, {{P.X - PostW * 0.5f, P.Base + 1.f}, {TopX - PostW * 0.45f, P.Top + PostW * 0.15f}, {TopX + PostW * 0.45f, P.Top - PostW * 0.15f}, {P.X + PostW * 0.5f, P.Base + 1.f}}, WoodDark);
				FillPolygon(C, {{P.X - PostW * 0.5f, P.Base + 1.f}, {TopX - PostW * 0.45f, P.Top + PostW * 0.15f}, {TopX - PostW * 0.05f, P.Top + PostW * 0.03f}, {P.X - PostW * 0.08f, P.Base + 1.f}}, WoodMid);
				FillPolygon(C, {{TopX - PostW * 0.45f, P.Top + PostW * 0.15f}, {TopX + PostW * 0.45f, P.Top - PostW * 0.15f}, {TopX + PostW * 0.45f, P.Top + PostW * 0.1f}, {TopX - PostW * 0.45f, P.Top + PostW * 0.4f}}, WoodLight);
				FillCapsule(C, TopX - PostW * 0.25f, P.Top + PostW * 0.8f, P.X - PostW * 0.25f, P.Base - PostW * 0.5f, 0.4f, 0.4f, WoodLight, 0.35f);
			}
			const float RailR = C.T(3.f);
			for (int32_t I = 0; I < Posts; ++I)
			{
				const FPost& A = PostList[static_cast<size_t>(I)];
				const FPost& B = PostList[static_cast<size_t>(I + 1)];
				for (float Height : {0.3f, 0.7f})
				{
					const float AY = Lerp(A.Top, A.Base, Height);
					const float BY = Lerp(B.Top, B.Base, Height);
					const float AX = A.X + A.Tilt * PostH * (1.f - Height);
					const float BX = B.X + B.Tilt * PostH * (1.f - Height);
					const float MX = (AX + BX) * 0.5f;
					const float MY = (AY + BY) * 0.5f + C.T(1.5f);
					FillCapsule(C, AX, AY + RailR * 0.6f, MX, MY + RailR * 0.6f, RailR, RailR, ShadowInk, 0.25f);
					FillCapsule(C, MX, MY + RailR * 0.6f, BX, BY + RailR * 0.6f, RailR, RailR, ShadowInk, 0.25f);
					FillCapsule(C, AX, AY, MX, MY, RailR, RailR, WoodDark);
					FillCapsule(C, MX, MY, BX, BY, RailR, RailR, WoodDark);
					FillCapsule(C, AX, AY - RailR * 0.25f, MX, MY - RailR * 0.25f, RailR * 0.6f, RailR * 0.6f, WoodMid);
					FillCapsule(C, MX, MY - RailR * 0.25f, BX, BY - RailR * 0.25f, RailR * 0.6f, RailR * 0.6f, WoodMid);
					FillCapsule(C, AX, AY - RailR * 0.6f, MX, MY - RailR * 0.6f, RailR * 0.2f, RailR * 0.2f, WoodLight, 0.8f);
					FillCapsule(C, MX, MY - RailR * 0.6f, BX, BY - RailR * 0.6f, RailR * 0.2f, RailR * 0.2f, WoodLight, 0.8f);
					FillCircle(C, AX, AY, RailR * 0.25f, FRGB{0.2f, 0.18f, 0.16f});
				}
			}
			// Tufts at the foot of every post.
			for (int32_t I = 0; I < Posts; ++I)
			{
				const FPost& P = PostList[static_cast<size_t>(I)];
				for (int32_t Blade = 0; Blade < 10; ++Blade)
				{
					const float BX = P.X + Rng.Range(-1.4f, 1.4f) * PostW;
					const float Len = C.T(Rng.Range(8.f, 18.f));
					DrawBlade(C, BX, P.Base + Rng.Range(0.f, 2.f), Len, Rng.Range(-0.5f, 0.5f) * Len, C.T(0.8f), GrassColor(FenceDepth));
				}
			}
		}

		// Bushes along the crest, some in flower.
		for (int32_t I = 0; I < 8; ++I)
		{
			const float X = (I + Rng.Range(0.2f, 0.8f)) * W / 8.f;
			const float R = C.T(Rng.Range(18.f, 30.f));
			const float Base = GroundY(X, Rng.Range(2.f, 8.f));
			DrawGroundShadow(C, X, Base, R * 1.6f, FTint{});
			for (int32_t Part = 0; Part < 3; ++Part)
			{
				DrawCanopy(C, Rng, X + (Part - 1) * R * 0.8f, Base - R * Rng.Range(0.55f, 0.8f), R * Rng.Range(0.7f, 1.f), FRGB{0.27f, 0.52f, 0.2f}, FTint{});
			}
			if (Rng.Chance(0.6f))
			{
				const FRGB Blossom = Rng.Chance(0.5f) ? FRGB{0.98f, 0.62f, 0.75f} : FRGB{0.99f, 0.98f, 0.92f};
				for (int32_t Bloom = 0; Bloom < 24; ++Bloom)
				{
					FillCircle(C, X + Rng.Range(-1.8f, 1.8f) * R, Base - R * Rng.Range(0.3f, 1.4f), C.T(Rng.Range(1.f, 1.8f)), Blossom, 0.9f);
				}
			}
		}

		// A thick fringe of blades along the crest so the silhouette reads as grass.
		for (float X = 0.f; X < W; X += C.T(1.6f))
		{
			const float Depth = Rng.Range(0.f, 5.f);
			const float Len = C.T(Rng.Range(5.f, 17.f));
			DrawBlade(C, X + Rng.Range(-1.f, 1.f), GroundY(X, Depth) + 1.f, Len, Rng.Range(-0.55f, 0.55f) * Len, C.T(0.8f), GrassColor(Depth), Rng.Range(0.7f, 1.f));
		}
	}

	// ------------------------------------------------------------------------------------------
	// Front trees: big trees right in front of the camera, drawn over the action. They are seen
	// much larger than anything in the backdrop, so their leaf clumps are shaded as lit volumes
	// and their bark texture follows the wood.
	// ------------------------------------------------------------------------------------------

	/** Sun direction for the big trees, in texel space (X right, Y down, Z towards the viewer): high on the left. */
	constexpr float TreeLightX = -0.61f;
	constexpr float TreeLightY = -0.61f;
	constexpr float TreeLightZ = 0.51f;

	/** Plane Z the big trees grow from, below the bottom of the view. */
	constexpr float TreeBaseZ = -1320.f;

	/** Five tones, from deep shadow to highlight. */
	struct FTones
	{
		FRGB Tone[5];
	};

	constexpr FTones OakLeaves{{{0.06f, 0.16f, 0.05f}, {0.13f, 0.3f, 0.09f}, {0.25f, 0.46f, 0.14f}, {0.42f, 0.62f, 0.2f}, {0.66f, 0.79f, 0.34f}}};
	constexpr FTones BirchLeaves{{{0.13f, 0.25f, 0.06f}, {0.28f, 0.46f, 0.12f}, {0.47f, 0.65f, 0.19f}, {0.67f, 0.8f, 0.29f}, {0.86f, 0.92f, 0.5f}}};
	constexpr FTones FirNeedles{{{0.03f, 0.09f, 0.08f}, {0.06f, 0.19f, 0.15f}, {0.12f, 0.31f, 0.22f}, {0.22f, 0.45f, 0.3f}, {0.4f, 0.6f, 0.4f}}};
	constexpr FTones WillowLeaves{{{0.11f, 0.2f, 0.05f}, {0.25f, 0.39f, 0.1f}, {0.44f, 0.59f, 0.17f}, {0.63f, 0.75f, 0.29f}, {0.82f, 0.88f, 0.5f}}};
	constexpr FTones PoplarLeaves{{{0.04f, 0.13f, 0.06f}, {0.1f, 0.26f, 0.1f}, {0.2f, 0.41f, 0.16f}, {0.36f, 0.56f, 0.26f}, {0.62f, 0.74f, 0.52f}}};
	constexpr FTones Blossom{{{0.52f, 0.22f, 0.34f}, {0.76f, 0.42f, 0.54f}, {0.93f, 0.63f, 0.73f}, {0.99f, 0.81f, 0.87f}, {1.f, 0.95f, 0.97f}}};
	constexpr FTones CherryLeaves{{{0.1f, 0.18f, 0.06f}, {0.2f, 0.33f, 0.1f}, {0.33f, 0.48f, 0.15f}, {0.48f, 0.62f, 0.22f}, {0.66f, 0.76f, 0.36f}}};
	constexpr FTones PineNeedles{{{0.04f, 0.12f, 0.11f}, {0.09f, 0.23f, 0.19f}, {0.17f, 0.35f, 0.28f}, {0.29f, 0.49f, 0.37f}, {0.5f, 0.65f, 0.48f}}};
	constexpr FTones ShrubLeaves{{{0.05f, 0.14f, 0.05f}, {0.11f, 0.27f, 0.08f}, {0.21f, 0.42f, 0.12f}, {0.36f, 0.57f, 0.18f}, {0.56f, 0.72f, 0.3f}}};
	constexpr FTones OakBark{{{0.1f, 0.08f, 0.07f}, {0.21f, 0.17f, 0.13f}, {0.33f, 0.28f, 0.22f}, {0.47f, 0.41f, 0.33f}, {0.62f, 0.56f, 0.46f}}};
	constexpr FTones WillowBark{{{0.11f, 0.1f, 0.08f}, {0.23f, 0.21f, 0.16f}, {0.36f, 0.33f, 0.26f}, {0.5f, 0.46f, 0.37f}, {0.64f, 0.6f, 0.5f}}};
	constexpr FTones BirchBark{{{0.3f, 0.29f, 0.28f}, {0.56f, 0.55f, 0.53f}, {0.78f, 0.77f, 0.74f}, {0.9f, 0.89f, 0.86f}, {0.98f, 0.97f, 0.94f}}};
	constexpr FTones PineBarkLow{{{0.12f, 0.09f, 0.07f}, {0.25f, 0.18f, 0.13f}, {0.39f, 0.29f, 0.21f}, {0.53f, 0.41f, 0.3f}, {0.66f, 0.54f, 0.41f}}};
	constexpr FTones PineBarkHigh{{{0.27f, 0.13f, 0.08f}, {0.46f, 0.24f, 0.13f}, {0.64f, 0.37f, 0.21f}, {0.77f, 0.5f, 0.31f}, {0.88f, 0.66f, 0.47f}}};
	constexpr FTones CherryBark{{{0.1f, 0.05f, 0.05f}, {0.21f, 0.11f, 0.1f}, {0.35f, 0.19f, 0.17f}, {0.5f, 0.29f, 0.25f}, {0.68f, 0.47f, 0.41f}}};

	FRGB SampleTones(const FTones& Palette, float V)
	{
		const float Scaled = Clamp01(V) * 3.999f;
		const int32_t Index = static_cast<int32_t>(Scaled);
		// Mostly flat tones with short blends between them, like the cel shading of the rest of the scene.
		return Mix(Palette.Tone[Index], Palette.Tone[Index + 1], SmoothStep(0.25f, 0.75f, Scaled - static_cast<float>(Index)));
	}

	float AlphaAt(const FCanvas& C, float X, float Y)
	{
		const int32_t IX = C.Column(static_cast<int32_t>(std::floor(X)));
		const int32_t IY = static_cast<int32_t>(std::floor(Y));
		if (IX < 0 || IY < 0 || IY >= C.H)
		{
			return 0.f;
		}
		return C.Px[(static_cast<size_t>(IY) * C.W + IX) * 4 + 3];
	}

	/** A rounded mass of leaves, in texels. */
	struct FLeafClump
	{
		float X = 0.f;
		float Y = 0.f;
		float R = 1.f;
		/** Height over width: below 1 for flat pads of needles, above 1 for upright masses. */
		float Squash = 1.f;
		/** Brightness multiplier: clumps deep inside a crown are darker. */
		float Light = 1.f;
	};

	struct FFoliageStyle
	{
		const FTones* Palette = &OakLeaves;
		/** Size of the leaf texture, in plane units. */
		float LeafSize = 24.f;
		/** How ragged the clump outlines are, from 0 (smooth) to about 0.35 (airy). */
		float Ragged = 0.2f;
		/** Loose leaves around the silhouette, per leaf-width of clump outline. */
		float Fringe = 0.3f;
	};

	/** Appends clumps sorted by decreasing key, so the clumps with the largest keys end up furthest back. */
	void AppendBackToFront(std::vector<std::pair<float, FLeafClump>>& Items, std::vector<FLeafClump>& Out)
	{
		std::stable_sort(Items.begin(), Items.end(), [](const std::pair<float, FLeafClump>& A, const std::pair<float, FLeafClump>& B) { return A.first > B.first; });
		for (const std::pair<float, FLeafClump>& Item : Items)
		{
			Out.push_back(Item.second);
		}
		Items.clear();
	}

	/**
	 * Paints overlapping leaf clumps (later ones in front). Each clump is shaded like a ball lit from the upper left,
	 * casts a soft shadow on the clumps behind it, and leaf-sized noise breaks up its tones and outline.
	 * The crown darkens from ShadeTopY down to ShadeBottomY, where little light gets in.
	 */
	void PaintFoliage(FCanvas& C, const std::vector<FLeafClump>& Clumps, const FFoliageStyle& Style, float ShadeTopY, float ShadeBottomY, uint32_t Seed)
	{
		if (Clumps.empty())
		{
			return;
		}
		const float Reach = 1.f + Style.Ragged;
		float X0 = Clumps[0].X;
		float X1 = Clumps[0].X;
		float Y0 = Clumps[0].Y;
		float Y1 = Clumps[0].Y;
		for (const FLeafClump& Clump : Clumps)
		{
			X0 = std::min(X0, Clump.X - Clump.R * Reach - 2.f);
			X1 = std::max(X1, Clump.X + Clump.R * Reach + 2.f);
			Y0 = std::min(Y0, Clump.Y - Clump.R * Clump.Squash * Reach - 2.f);
			Y1 = std::max(Y1, Clump.Y + Clump.R * Clump.Squash * Reach + 2.f);
		}
		const float Leaf = C.T(Style.LeafSize);
		const FNoiseField LeafBig(Leaf, Leaf, 0, 2, Seed);
		const FNoiseField LeafSmall(Leaf * 0.38f, Leaf * 0.38f, 0, 1, Seed ^ 0x51u);
		const FNoiseField Outline(Leaf * 0.7f, Leaf * 0.7f, 0, 2, Seed ^ 0x52u);
		const int32_t Count = static_cast<int32_t>(Clumps.size());

		ForBox(C, X0, Y0, X1, Y1, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			const float Rough = 1.f + Style.Ragged * Signed(Outline(SX, SY));
			float Remaining = 1.f;
			float Covered = 0.f;
			float Shadow = 0.f;
			float Texture = -1.f;
			FRGB Sum{0.f, 0.f, 0.f};
			for (int32_t I = Count - 1; I >= 0 && Remaining > 0.004f; --I)
			{
				const FLeafClump& Clump = Clumps[static_cast<size_t>(I)];
				const float DX = SX - Clump.X;
				const float DY = (SY - Clump.Y) / Clump.Squash;
				const float Near = Clump.R * (Reach + 0.45f) + 1.f;
				if (std::abs(DX) > Near || std::abs(DY) > Near)
				{
					continue;
				}
				const float Dist = std::sqrt(DX * DX + DY * DY);
				const float Radius = Clump.R * Rough;
				const float Cov = Clamp01(Radius - Dist + 0.5f);
				if (Cov <= 0.f)
				{
					// Just outside a clump that is in front: it shades whatever lies below and right of it.
					const float Gap = (Dist - Radius) / (Clump.R * 0.45f);
					if (Gap < 1.f)
					{
						const float Facing = Clamp01(0.3f + 0.7f * (DX + DY) / (Dist * 1.4142f + 1e-3f));
						Shadow = std::max(Shadow, (1.f - Gap) * Facing);
					}
					continue;
				}
				if (Texture < -0.5f)
				{
					Texture = 0.55f * (LeafBig(SX, SY) - 0.5f) + 0.15f * (LeafSmall(SX, SY) - 0.5f);
				}
				const float NX = DX / std::max(Radius, 1.f);
				const float NY = DY / std::max(Radius, 1.f);
				const float NZ = std::sqrt(std::max(0.f, 1.f - NX * NX - NY * NY));
				const float Diffuse = NX * TreeLightX + NY * TreeLightY + NZ * TreeLightZ;
				const float Tone = (0.42f + 0.42f * Diffuse + Texture) * Clump.Light - 0.22f * SmoothStep(ShadeTopY, ShadeBottomY, SY) - 0.3f * Shadow;
				const float Take = Remaining * Cov;
				Sum = Add(Sum, Mul(SampleTones(*Style.Palette, Tone), Take));
				Covered += Take;
				Remaining -= Take;
			}
			if (Covered > 0.f)
			{
				C.Blend(X, Y, Mul(Sum, 1.f / Covered), Covered);
			}
		});

		// Loose leaves sticking out of the outer silhouette (never inside it, where other clumps hide them).
		FRng Rng(Seed, 7);
		for (const FLeafClump& Clump : Clumps)
		{
			const int32_t Leaves = static_cast<int32_t>(Tau * Clump.R * Style.Fringe / std::max(Leaf * 0.5f, 1.f));
			for (int32_t I = 0; I < Leaves; ++I)
			{
				const float Angle = Rng.Range(0.f, Tau);
				const float CA = std::cos(Angle);
				const float SA = std::sin(Angle);
				const float Dist = Clump.R * Rng.Range(0.92f, 1.12f);
				const float LX = Clump.X + CA * Dist;
				const float LY = Clump.Y + SA * Dist * Clump.Squash;
				if (AlphaAt(C, LX, LY) > 0.5f)
				{
					continue;
				}
				const float Size = Leaf * Rng.Range(0.18f, 0.32f);
				const float Tilt = Angle + Rng.Range(-0.8f, 0.8f);
				const float Tone = (0.42f + 0.38f * (CA * TreeLightX + SA * TreeLightY) + Rng.Range(-0.12f, 0.12f)) * Clump.Light - 0.22f * SmoothStep(ShadeTopY, ShadeBottomY, LY);
				FillCapsule(C, LX - std::cos(Tilt) * Size, LY - std::sin(Tilt) * Size, LX + std::cos(Tilt) * Size, LY + std::sin(Tilt) * Size, Size * 0.55f, Size * 0.2f, SampleTones(*Style.Palette, Tone));
			}
		}
	}

	/** A point on the axis of a branch, in texels, with the branch radius there. */
	struct FLimbNode
	{
		float X = 0.f;
		float Y = 0.f;
		float R = 1.f;
	};

	enum class EBark : int32_t
	{
		Oak,
		Willow,
		Birch,
		Pine,
		Cherry
	};

	/**
	 * Bark colour at a point given in wood coordinates (texels): Around runs across the branch, Along from its base.
	 * Across is -1 on the left edge of the branch and 1 on the right; Lit is the light level; Z the plane height.
	 */
	FRGB BarkColor(const FCanvas& C, EBark Bark, float Around, float Along, float Across, float Lit, float Z, float DarkBase, uint32_t Seed)
	{
		switch (Bark)
		{
		case EBark::Birch:
		{
			FRGB Col = SampleTones(BirchBark, Lit + 0.08f * Signed(Noise2(Around / C.T(10.f), Along / C.T(30.f), 0, Seed)));
			// Lenticels: short dark horizontal dashes.
			const float Dash = Noise2(Around / C.T(26.f), Along / C.T(4.f), 0, Seed ^ 0x11u);
			Col = Mix(Col, FRGB{0.14f, 0.12f, 0.11f}, SmoothStep(0.7f, 0.8f, Dash) * 0.85f);
			// Black scars.
			const float Scar = Noise2(Around / C.T(20.f), Along / C.T(28.f), 0, Seed ^ 0x12u);
			Col = Mix(Col, FRGB{0.1f, 0.09f, 0.08f}, SmoothStep(0.76f, 0.82f, Scar));
			// The foot of a birch turns dark and fissured.
			if (DarkBase > 0.f)
			{
				const float Edge = Along + C.T(70.f) * Signed(Noise2(Around / C.T(12.f), Along / C.T(40.f), 0, Seed ^ 0x13u));
				const float Foot = 1.f - SmoothStep(DarkBase * 0.55f, DarkBase, Edge);
				const float Fissure = Noise2(Around / C.T(6.f), Along / C.T(40.f), 0, Seed ^ 0x14u);
				Col = Mix(Col, SampleTones(OakBark, Lit * 0.85f - 0.3f * SmoothStep(0.45f, 0.6f, Fissure)), Foot);
			}
			return Col;
		}
		case EBark::Pine:
		{
			// Grey-brown plates low down, thin orange flakes higher up.
			const float Plate = Noise2(Around / C.T(11.f), Along / C.T(20.f), 0, Seed);
			const float Crack = 1.f - SmoothStep(0.f, 0.06f, std::abs(Plate - 0.5f));
			const float Flake = Signed(Noise2(Around / C.T(4.f), Along / C.T(7.f), 0, Seed ^ 0x21u));
			const float Tone = Lit + 0.1f * Flake - 0.35f * Crack;
			return Mix(SampleTones(PineBarkLow, Tone), SampleTones(PineBarkHigh, Tone + 0.05f), SmoothStep(250.f, 950.f, Z));
		}
		case EBark::Cherry:
		{
			// Glossy red-brown bark ringed with pale horizontal bands.
			FRGB Col = SampleTones(CherryBark, Lit + 0.08f * Signed(Noise2(Around / C.T(8.f), Along / C.T(25.f), 0, Seed)));
			const float Band = Noise2(Around / C.T(30.f), Along / C.T(3.f), 0, Seed ^ 0x31u);
			Col = Mix(Col, Lighten(Col, 0.35f), SmoothStep(0.68f, 0.78f, Band) * 0.8f);
			return Mix(Col, FRGB{0.85f, 0.7f, 0.66f}, SmoothStep(0.8f, 0.95f, Lit) * 0.35f);
		}
		case EBark::Oak:
		case EBark::Willow:
		default:
		{
			// Rugged ridges split by long furrows, with moss on the shaded side low down.
			const float Ridge = Noise2(Around / C.T(9.f), Along / C.T(70.f), 0, Seed);
			const float Furrow = 1.f - SmoothStep(0.f, 0.07f, std::abs(Ridge - 0.5f));
			const float Grain = Signed(Noise2(Around / C.T(3.f), Along / C.T(14.f), 0, Seed ^ 0x41u));
			const FRGB Col = SampleTones(Bark == EBark::Willow ? WillowBark : OakBark, Lit + 0.1f * Grain + 0.12f * Signed(Ridge) - 0.4f * Furrow);
			const float Moss = SmoothStep(0.1f, 0.7f, Across) * (1.f - SmoothStep(-700.f, -200.f, Z)) * SmoothStep(0.45f, 0.6f, Noise2(Around / C.T(14.f), Along / C.T(30.f), 0, Seed ^ 0x42u));
			return Mix(Col, Mix(FRGB{0.2f, 0.32f, 0.1f}, FRGB{0.36f, 0.5f, 0.16f}, Lit), Moss * 0.85f);
		}
		}
	}

	/** Paints a tapered branch along a polyline, shaded as a lit cylinder, with bark that follows the wood. DarkBase is in texels. */
	void PaintLimb(FCanvas& C, const std::vector<FLimbNode>& Nodes, EBark Bark, float DarkBase, uint32_t Seed)
	{
		if (Nodes.size() < 2)
		{
			return;
		}
		const size_t Segments = Nodes.size() - 1;
		std::vector<float> Start(Nodes.size(), 0.f);
		float X0 = Nodes[0].X;
		float X1 = Nodes[0].X;
		float Y0 = Nodes[0].Y;
		float Y1 = Nodes[0].Y;
		for (size_t I = 0; I < Nodes.size(); ++I)
		{
			const FLimbNode& Node = Nodes[I];
			X0 = std::min(X0, Node.X - Node.R - 1.f);
			X1 = std::max(X1, Node.X + Node.R + 1.f);
			Y0 = std::min(Y0, Node.Y - Node.R - 1.f);
			Y1 = std::max(Y1, Node.Y + Node.R + 1.f);
			if (I > 0)
			{
				const float DX = Node.X - Nodes[I - 1].X;
				const float DY = Node.Y - Nodes[I - 1].Y;
				Start[I] = Start[I - 1] + std::sqrt(DX * DX + DY * DY);
			}
		}

		ForBox(C, X0, Y0, X1, Y1, [&](int32_t X, int32_t Y, float SX, float SY)
		{
			float Best = 1e9f;
			size_t BestSegment = 0;
			float BestT = 0.f;
			float BestR = 1.f;
			float AxisX = 0.f;
			float AxisY = 0.f;
			for (size_t I = 0; I < Segments; ++I)
			{
				const FLimbNode& A = Nodes[I];
				const FLimbNode& B = Nodes[I + 1];
				const float VX = B.X - A.X;
				const float VY = B.Y - A.Y;
				const float T = Clamp01(((SX - A.X) * VX + (SY - A.Y) * VY) / std::max(VX * VX + VY * VY, 1e-4f));
				const float PX = A.X + VX * T;
				const float PY = A.Y + VY * T;
				const float Rad = Lerp(A.R, B.R, T);
				const float Dist = std::sqrt((SX - PX) * (SX - PX) + (SY - PY) * (SY - PY)) - Rad;
				if (Dist < Best)
				{
					Best = Dist;
					BestSegment = I;
					BestT = T;
					BestR = Rad;
					AxisX = PX;
					AxisY = PY;
				}
			}
			const float Cov = Clamp01(0.5f - Best) * std::min(1.f, BestR * 2.f);
			if (Cov <= 0.f)
			{
				return;
			}
			const FLimbNode& From = Nodes[BestSegment];
			const FLimbNode& To = Nodes[BestSegment + 1];
			const float SegmentLength = std::sqrt(std::max((To.X - From.X) * (To.X - From.X) + (To.Y - From.Y) * (To.Y - From.Y), 1e-4f));
			const float DirX = (To.X - From.X) / SegmentLength;
			const float DirY = (To.Y - From.Y) / SegmentLength;
			const float Radius = std::max(BestR, 0.5f);
			const float OX = (SX - AxisX) / Radius;
			const float OY = (SY - AxisY) / Radius;
			const float Across = std::max(-1.f, std::min(1.f, OX * -DirY + OY * DirX));
			const float Len2 = OX * OX + OY * OY;
			const float NormScale = Len2 > 1.f ? 1.f / std::sqrt(Len2) : 1.f;
			const float NX = OX * NormScale;
			const float NY = OY * NormScale;
			const float NZ = std::sqrt(std::max(0.f, 1.f - NX * NX - NY * NY));
			const float Diffuse = NX * TreeLightX + NY * TreeLightY + NZ * TreeLightZ;
			const float Around = std::asin(Across) * Radius;
			const float Along = Start[BestSegment] + BestT * SegmentLength;
			C.Blend(X, Y, BarkColor(C, Bark, Around, Along, Across, 0.4f + 0.5f * Diffuse, C.ZOf(SY), DarkBase, Seed), Cov);
		});
	}

	/** A point part way along a branch (T from 0 at its base to 1 at its tip). */
	FLimbNode LimbPoint(const std::vector<FLimbNode>& Nodes, float T)
	{
		const float F = Clamp01(T) * static_cast<float>(Nodes.size() - 1);
		const size_t I = std::min(static_cast<size_t>(F), Nodes.size() - 2);
		const float Frac = F - static_cast<float>(I);
		const FLimbNode& A = Nodes[I];
		const FLimbNode& B = Nodes[I + 1];
		return FLimbNode{Lerp(A.X, B.X, Frac), Lerp(A.Y, B.Y, Frac), Lerp(A.R, B.R, Frac)};
	}

	/** A branch curving from A through control point K to B (texels), its radius tapering from RA to RB, a little crooked. */
	std::vector<FLimbNode> CurvedLimb(FRng& Rng, float AX, float AY, float KX, float KY, float BX, float BY, float RA, float RB, float Wobble, int32_t Steps)
	{
		std::vector<FLimbNode> Nodes;
		for (int32_t I = 0; I <= Steps; ++I)
		{
			const float T = static_cast<float>(I) / static_cast<float>(Steps);
			const float U = 1.f - T;
			float X = U * U * AX + 2.f * U * T * KX + T * T * BX;
			float Y = U * U * AY + 2.f * U * T * KY + T * T * BY;
			if (I > 0 && I < Steps)
			{
				X += Rng.Range(-1.f, 1.f) * Wobble;
				Y += Rng.Range(-1.f, 1.f) * Wobble;
			}
			Nodes.push_back(FLimbNode{X, Y, RA * std::pow(RB / RA, T)});
		}
		return Nodes;
	}

	/** A trunk rising from its base to its top (texels) with a gentle S-bend, flared at the foot. */
	std::vector<FLimbNode> TrunkPath(FRng& Rng, float BaseX, float BaseY, float TopX, float TopY, float BaseR, float TopR, float Bend, int32_t Steps = 12)
	{
		const float Phase = Rng.Range(0.f, Tau);
		std::vector<FLimbNode> Nodes;
		for (int32_t I = 0; I <= Steps; ++I)
		{
			const float T = static_cast<float>(I) / static_cast<float>(Steps);
			const float X = Lerp(BaseX, TopX, T) + Bend * std::sin(T * 3.1f + Phase) * std::sin(T * Tau * 0.5f);
			Nodes.push_back(FLimbNode{X, Lerp(BaseY, TopY, T), Lerp(BaseR, TopR, std::sqrt(T))});
		}
		return Nodes;
	}

	/** Elliptical crown of a broadleaf tree, in texels. */
	struct FCrown
	{
		float X, Y, RX, RY;
	};

	/** Front clumps cover the whole crown, the ones near the rim behind the inner ones; darker back clumps fill its core. */
	void ScatterCrown(FRng& Rng, const FCrown& Crown, float MinR, float MaxR, int32_t Count, std::vector<FLeafClump>& Back, std::vector<FLeafClump>& Front)
	{
		const int32_t BackCount = std::max(3, Count / 3);
		for (int32_t I = 0; I < BackCount; ++I)
		{
			const float Angle = Rng.Range(0.f, Tau);
			const float Dist = std::sqrt(Rng.F()) * 0.7f;
			const float R = MaxR * Rng.Range(0.95f, 1.3f);
			Back.push_back(FLeafClump{Crown.X + std::cos(Angle) * Dist * std::max(0.f, Crown.RX - R * 0.5f), Crown.Y + std::sin(Angle) * Dist * std::max(0.f, Crown.RY - R * 0.5f), R, 1.f, Rng.Range(0.66f, 0.78f)});
		}
		std::vector<std::pair<float, FLeafClump>> Items;
		for (int32_t I = 0; I < Count; ++I)
		{
			const float Angle = Rng.Range(0.f, Tau);
			const float Dist = std::pow(Rng.F(), 0.4f);
			const float R = Rng.Range(MinR, MaxR) * (1.f - 0.2f * Dist);
			const float PX = Crown.X + std::cos(Angle) * Dist * std::max(0.f, Crown.RX - R * 0.7f);
			const float PY = Crown.Y + std::sin(Angle) * Dist * std::max(0.f, Crown.RY - R * 0.7f);
			// Rim clumps go further back, so the crown bulges towards the viewer.
			Items.emplace_back(Dist + Rng.Range(-0.15f, 0.15f), FLeafClump{PX, PY, R, 1.f, Rng.Range(0.9f, 1.06f)});
		}
		AppendBackToFront(Items, Front);
	}

	/**
	 * Limbs from the top of a trunk into its crown: a leader carrying on into the middle, then limbs fanning out
	 * across the upper half, each with a couple of side branches. Spread 0 sends them up first, 1 out first.
	 */
	void PaintCrownLimbs(FCanvas& C, FRng& Rng, float ForkX, float ForkY, float ForkR, const FCrown& Crown, int32_t Limbs, float Spread, EBark Bark, uint32_t Seed)
	{
		const std::vector<FLimbNode> Leader = CurvedLimb(Rng, ForkX, ForkY + ForkR * 0.5f, Lerp(ForkX, Crown.X, 0.3f), Lerp(ForkY, Crown.Y, 0.6f), Crown.X + Rng.Range(-0.15f, 0.15f) * Crown.RX, Crown.Y - Crown.RY * 0.35f, ForkR * 0.8f, ForkR * 0.2f, ForkR * 0.1f, 10);
		PaintLimb(C, Leader, Bark, 0.f, Seed);
		for (int32_t I = 0; I < Limbs; ++I)
		{
			const float Fraction = (static_cast<float>(I) + Rng.Range(0.25f, 0.75f)) / static_cast<float>(Limbs);
			const float Angle = Lerp(-0.47f, -0.03f, Fraction) * Tau;
			const float EndX = Crown.X + std::cos(Angle) * Crown.RX * Rng.Range(0.55f, 0.82f);
			const float EndY = Crown.Y + std::sin(Angle) * Crown.RY * Rng.Range(0.4f, 0.75f);
			const FLimbNode From = LimbPoint(Leader, Rng.Range(0.f, 0.12f));
			const float KX = Lerp(From.X, EndX, 0.2f + 0.45f * Spread);
			const float KY = Lerp(From.Y, EndY, 0.75f - 0.45f * Spread);
			const float Radius = std::min(From.R * 0.8f, ForkR * Rng.Range(0.4f, 0.58f));
			const std::vector<FLimbNode> Limb = CurvedLimb(Rng, From.X, From.Y, KX, KY, EndX, EndY, Radius, Radius * 0.16f, Radius * 0.22f, 10);
			PaintLimb(C, Limb, Bark, 0.f, Seed + 17u * static_cast<uint32_t>(I + 1));
			const int32_t Sides = Rng.IRange(2, 3);
			for (int32_t J = 0; J < Sides; ++J)
			{
				const FLimbNode Fork = LimbPoint(Limb, Rng.Range(0.35f, 0.8f));
				const float BranchAngle = Angle + Rng.Range(-0.9f, 0.9f);
				const float Length = Crown.RX * Rng.Range(0.22f, 0.4f);
				const float TipX = Fork.X + std::cos(BranchAngle) * Length;
				const float TipY = Fork.Y + std::sin(BranchAngle) * Length * 0.7f;
				const std::vector<FLimbNode> Branch = CurvedLimb(Rng, Fork.X, Fork.Y, Lerp(Fork.X, TipX, 0.5f), Lerp(Fork.Y, TipY, 0.5f) - Length * 0.08f, TipX, TipY, Fork.R * 0.6f, Fork.R * 0.12f, Fork.R * 0.3f, 6);
				PaintLimb(C, Branch, Bark, 0.f, Seed + 101u * static_cast<uint32_t>(I + 1) + static_cast<uint32_t>(J));
			}
		}
	}

	/** A fern: arching fronds fanning out of its base (texels). */
	void PaintFern(FCanvas& C, FRng& Rng, float X, float Y, float Size, float Light)
	{
		const FRGB Dark{0.11f, 0.27f, 0.08f};
		const FRGB Mid{0.24f, 0.46f, 0.13f};
		const FRGB Bright{0.45f, 0.65f, 0.22f};
		const int32_t Fronds = Rng.IRange(7, 10);
		for (int32_t Frond = 0; Frond < Fronds; ++Frond)
		{
			const float Angle = Lerp(-2.7f, -0.45f, (static_cast<float>(Frond) + Rng.Range(0.2f, 0.8f)) / static_cast<float>(Fronds));
			const float Len = Size * Rng.Range(0.75f, 1.f) * (0.75f - 0.25f * std::sin(Angle));
			const float TipX = X + std::cos(Angle) * Len;
			const float TipY = Y + std::sin(Angle) * Len * 0.75f + Len * 0.25f;
			const float KX = X + std::cos(Angle) * Len * 0.55f;
			const float KY = Y + std::sin(Angle) * Len * 0.95f;
			// Fronds leaning left face the sun.
			const float Facing = Clamp01(0.5f - 0.5f * std::cos(Angle));
			const FRGB Upper = Mul(Mix(Mid, Bright, 0.3f + 0.6f * Facing), Light);
			const FRGB Lower = Mul(Mix(Dark, Mid, 0.3f + 0.5f * Facing), Light);
			const int32_t Steps = 16;
			float PrevX = X;
			float PrevY = Y;
			for (int32_t Step = 1; Step <= Steps; ++Step)
			{
				const float T = static_cast<float>(Step) / static_cast<float>(Steps);
				const float U = 1.f - T;
				const float PX = U * U * X + 2.f * U * T * KX + T * T * TipX;
				const float PY = U * U * Y + 2.f * U * T * KY + T * T * TipY;
				const float Stem = std::max(0.4f, Size * 0.012f * (1.2f - T));
				FillCapsule(C, PrevX, PrevY, PX, PY, Stem, Stem, Lower);
				if (T > 0.12f)
				{
					const float DX = PX - PrevX;
					const float DY = PY - PrevY;
					const float DLen = std::max(std::sqrt(DX * DX + DY * DY), 1e-3f);
					const float NX = -DY / DLen;
					const float NY = DX / DLen;
					const float Leaflet = Size * 0.16f * std::pow(1.f - T, 0.7f) * SmoothStep(0.1f, 0.3f, T) + Size * 0.015f;
					for (float Side : {-1.f, 1.f})
					{
						const float LX = PX + (NX * Side * 0.8f + DX / DLen * 0.6f) * Leaflet;
						const float LY = PY + (NY * Side * 0.8f + DY / DLen * 0.6f) * Leaflet + Leaflet * 0.25f;
						FillCapsule(C, PX, PY, LX, LY, Leaflet * 0.22f, Leaflet * 0.06f, NY * Side < 0.f ? Upper : Lower);
					}
				}
				PrevX = PX;
				PrevY = PY;
			}
		}
	}

	/** Shrub, ferns, tall grass and a few wildflowers around the foot of a tree (plane units). */
	void PaintUndergrowth(FCanvas& C, FRng& Rng, float X0, float HalfWidth, uint32_t Seed)
	{
		const float Side = Rng.Chance(0.5f) ? -1.f : 1.f;
		std::vector<FLeafClump> Shrub;
		const float ShrubX = X0 + Side * HalfWidth * Rng.Range(0.3f, 0.65f);
		for (int32_t I = 0; I < 9; ++I)
		{
			Shrub.push_back(FLeafClump{C.T(ShrubX + Rng.Range(-170.f, 170.f)), C.YOf(Rng.Range(-960.f, -780.f)), C.T(Rng.Range(60.f, 105.f)), Rng.Range(0.75f, 0.95f), Rng.Range(0.88f, 1.05f)});
		}
		std::sort(Shrub.begin(), Shrub.end(), [](const FLeafClump& A, const FLeafClump& B) { return A.Y < B.Y; });
		PaintFoliage(C, Shrub, FFoliageStyle{&ShrubLeaves, 17.f, 0.26f, 0.45f}, C.YOf(-720.f), C.YOf(-1000.f), Seed ^ 0x61u);

		for (int32_t I = 0; I < 2; ++I)
		{
			PaintFern(C, Rng, C.T(X0 - Side * HalfWidth * Rng.Range(0.25f, 0.8f)), C.YOf(Rng.Range(-1040.f, -960.f)), C.T(Rng.Range(230.f, 320.f)), Rng.Range(0.88f, 1.05f));
		}

		const FRGB GrassTones[] = {FRGB{0.3f, 0.55f, 0.15f}, FRGB{0.42f, 0.66f, 0.2f}, FRGB{0.22f, 0.43f, 0.12f}, FRGB{0.55f, 0.72f, 0.28f}};
		for (int32_t Tuft = 0; Tuft < 8; ++Tuft)
		{
			const float GX = C.T(X0 + Rng.Range(-1.f, 1.f) * HalfWidth);
			const float GY = C.YOf(Rng.Range(-1060.f, -960.f));
			const int32_t Blades = Rng.IRange(10, 18);
			for (int32_t Blade = 0; Blade < Blades; ++Blade)
			{
				const float Offset = Rng.Range(-1.f, 1.f);
				const float Len = C.T(Rng.Range(110.f, 230.f)) * (1.f - 0.35f * std::abs(Offset));
				DrawBlade(C, GX + Offset * C.T(45.f), GY, Len, (Offset * 0.5f + Rng.Range(-0.3f, 0.3f)) * Len, C.T(Rng.Range(4.f, 6.5f)), GrassTones[Rng.IRange(0, 3)]);
			}
		}

		for (int32_t I = 0; I < 7; ++I)
		{
			const float FX = C.T(X0 + Rng.Range(-1.f, 1.f) * HalfWidth);
			DrawFlower(C, Rng, Rng.Chance(0.5f) ? EFlower::Daisy : EFlower::Poppy, FX, C.YOf(Rng.Range(-900.f, -760.f)), C.T(Rng.Range(11.f, 16.f)));
		}
	}

	/** A spreading oak: massive furrowed trunk, wide limbs and a broad, dense crown reaching out of the top of the view. */
	void PaintOak(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const float S = Rng.Range(0.92f, 1.08f);
		const float ForkX = X0 + Rng.Range(-50.f, 50.f);
		const float ForkZ = Rng.Range(120.f, 200.f);
		const FCrown Crown{C.T(ForkX + Rng.Range(-60.f, 60.f)), C.YOf(ForkZ + 600.f * S), C.T(860.f * S), C.T(500.f * S)};
		std::vector<FLeafClump> Back;
		std::vector<FLeafClump> Front;
		ScatterCrown(Rng, Crown, C.T(120.f * S), C.T(210.f * S), 40, Back, Front);
		const FFoliageStyle Style{&OakLeaves, 26.f, 0.2f, 0.35f};
		const float ShadeTop = Crown.Y - Crown.RY;
		const float ShadeBottom = Crown.Y + Crown.RY;

		PaintFoliage(C, Back, Style, ShadeTop, ShadeBottom, Seed ^ 0xA1u);
		const float TrunkR = C.T(115.f * S);
		PaintLimb(C, TrunkPath(Rng, C.T(X0), C.YOf(TreeBaseZ), C.T(ForkX), C.YOf(ForkZ), TrunkR * 1.25f, TrunkR * 0.78f, C.T(30.f)), EBark::Oak, 0.f, Seed ^ 0xA2u);
		PaintCrownLimbs(C, Rng, C.T(ForkX), C.YOf(ForkZ), TrunkR * 0.78f, Crown, 6, 1.f, EBark::Oak, Seed ^ 0xA3u);
		PaintFoliage(C, Front, Style, ShadeTop, ShadeBottom, Seed ^ 0xA4u);
	}

	/** A young fir: tiers of drooping needle pads narrowing to a spire. Plane units. */
	void PaintYoungFir(FCanvas& C, FRng& Rng, float X, float Height, uint32_t Seed)
	{
		const float TopZ = TreeBaseZ + Height;
		const float CenterX = C.T(X);
		PaintLimb(C, TrunkPath(Rng, CenterX, C.YOf(TreeBaseZ), CenterX, C.YOf(TopZ - Height * 0.3f), C.T(26.f), C.T(10.f), 0.f), EBark::Oak, 0.f, Seed);

		std::vector<FLeafClump> Clumps;
		const int32_t Tiers = 16;
		for (int32_t Index = 0; Index < Tiers; Index += 2)
		{
			const float T = static_cast<float>(Index) / static_cast<float>(Tiers - 1);
			const float Half = Lerp(30.f, 360.f, std::pow(T, 0.85f));
			Clumps.push_back(FLeafClump{CenterX, C.YOf(TopZ - 40.f - T * Height * 0.92f) + C.T(20.f), C.T(Half * 0.75f), 0.6f, 0.62f});
		}
		std::vector<std::pair<float, FLeafClump>> Tier;
		// Bottom tiers first: each tier hides the top of the one below it.
		for (int32_t Index = Tiers - 1; Index >= 0; --Index)
		{
			const float T = static_cast<float>(Index) / static_cast<float>(Tiers - 1);
			const float TierZ = TopZ - 40.f - T * Height * 0.92f;
			const float Half = Lerp(30.f, 360.f, std::pow(T, 0.85f));
			const int32_t Count = 3 + static_cast<int32_t>(Half / 45.f);
			for (int32_t J = 0; J < Count; ++J)
			{
				const float U = Lerp(-1.f, 1.f, (static_cast<float>(J) + 0.5f) / static_cast<float>(Count)) + Rng.Range(-0.1f, 0.1f);
				// Branch tips droop.
				Tier.emplace_back(std::abs(U), FLeafClump{CenterX + C.T(U * Half), C.YOf(TierZ) + C.T(40.f * U * U), C.T(Lerp(42.f, 85.f, T) * Rng.Range(0.9f, 1.1f)), 0.42f, Rng.Range(0.9f, 1.05f)});
			}
			AppendBackToFront(Tier, Clumps);
		}
		Clumps.push_back(FLeafClump{CenterX, C.YOf(TopZ - 40.f), C.T(28.f), 2.2f, 1.f});
		PaintFoliage(C, Clumps, FFoliageStyle{&FirNeedles, 11.f, 0.3f, 0.6f}, C.YOf(TopZ), C.YOf(TreeBaseZ + 100.f), Seed ^ 0x3u);
	}

	/** Three slender white birches leaning apart, with airy foliage on drooping twigs, and a young fir at their side. */
	void PaintBirches(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const float StemOffsets[] = {-330.f, -190.f, -40.f};
		const float StemLeans[] = {-0.085f, 0.01f, 0.075f};
		const float TopZ = 1450.f;
		std::vector<std::vector<FLimbNode>> Stems;
		std::vector<std::vector<FLimbNode>> Twigs;
		std::vector<FLeafClump> Back;
		std::vector<FLeafClump> Front;
		for (int32_t I = 0; I < 3; ++I)
		{
			const float BaseX = X0 + StemOffsets[I] + Rng.Range(-25.f, 25.f);
			const float Lean = StemLeans[I] + Rng.Range(-0.015f, 0.015f);
			const float TopX = BaseX + Lean * (TopZ - TreeBaseZ);
			const float Radius = Rng.Range(30.f, 40.f);
			Stems.push_back(TrunkPath(Rng, C.T(BaseX), C.YOf(TreeBaseZ), C.T(TopX), C.YOf(TopZ), C.T(Radius), C.T(Radius * 0.28f), C.T(28.f)));
			for (int32_t K = 0; K < 38; ++K)
			{
				const float Z = Rng.Range(280.f, 1450.f);
				const FLimbNode OnStem = LimbPoint(Stems.back(), (Z - TreeBaseZ) / (TopZ - TreeBaseZ));
				const float Side = Rng.Chance(0.5f + Lean * 3.f) ? 1.f : -1.f;
				const float Reach = C.T(Rng.Range(50.f, 240.f) * (1.f - 0.45f * SmoothStep(900.f, 1450.f, Z)));
				const float CX = OnStem.X + Side * Reach;
				const float CY = OnStem.Y + C.T(Rng.Range(40.f, 140.f));
				FLeafClump Clump{CX, CY, C.T(Rng.Range(30.f, 54.f)), Rng.Range(1.1f, 1.6f), Rng.Range(0.9f, 1.06f)};
				if (Rng.Chance(0.3f))
				{
					Clump.Light *= 0.75f;
					Back.push_back(Clump);
				}
				else
				{
					Front.push_back(Clump);
				}
				Twigs.push_back(CurvedLimb(Rng, OnStem.X, OnStem.Y, Lerp(OnStem.X, CX, 0.55f), OnStem.Y - C.T(15.f), CX, CY, C.T(7.f), C.T(2.f), C.T(3.f), 6));
			}
		}
		const FFoliageStyle Style{&BirchLeaves, 15.f, 0.36f, 0.65f};
		PaintFoliage(C, Back, Style, C.YOf(TopZ), C.YOf(300.f), Seed ^ 0xB1u);
		for (size_t I = 0; I < Stems.size(); ++I)
		{
			PaintLimb(C, Stems[I], EBark::Birch, C.T(420.f), Seed + 13u * static_cast<uint32_t>(I));
		}
		for (size_t I = 0; I < Twigs.size(); ++I)
		{
			PaintLimb(C, Twigs[I], EBark::Cherry, 0.f, Seed + 7u * static_cast<uint32_t>(I));
		}
		PaintFoliage(C, Front, Style, C.YOf(TopZ), C.YOf(300.f), Seed ^ 0xB2u);
		PaintYoungFir(C, Rng, X0 + 380.f + Rng.Range(-40.f, 40.f), Rng.Range(1000.f, 1150.f), Seed ^ 0xB5u);
	}

	/** One hanging willow wand (texels): it arches out of the crown, then falls, thick with narrow leaves. */
	void PaintWillowStrand(FCanvas& C, FRng& Rng, float X, float Y, float Out, float Len, float Sway, float Light)
	{
		const float KX = X + Out * 0.85f;
		const float KY = Y - C.T(70.f);
		const float EndX = X + Out + Sway;
		const float EndY = Y + Len;
		const int32_t Steps = std::max(4, static_cast<int32_t>((Len + std::abs(Out)) / C.T(7.f)));
		const FRGB Twig = Mul(FRGB{0.35f, 0.33f, 0.16f}, Light);
		float PrevX = X;
		float PrevY = Y;
		for (int32_t I = 1; I <= Steps; ++I)
		{
			const float T = static_cast<float>(I) / static_cast<float>(Steps);
			const float U = 1.f - T;
			const float PX = U * U * X + 2.f * U * T * KX + T * T * EndX;
			const float PY = U * U * Y + 2.f * U * T * KY + T * T * EndY;
			FillCapsule(C, PrevX, PrevY, PX, PY, C.T(1.2f), C.T(1.2f), Twig, 0.7f);
			const float Heading = std::atan2(PY - PrevY, PX - PrevX);
			const float LeafLen = C.T(Lerp(24.f, 13.f, T)) * Rng.Range(0.85f, 1.15f);
			for (float Side : {-1.f, 1.f})
			{
				const float Angle = Heading + Side * Rng.Range(0.3f, 0.7f);
				// The tips hang out of the crown's shade; leaves on the left of the wand catch the sun.
				const float Tone = (0.42f + 0.22f * T + 0.07f * Side) * Light + Rng.Range(-0.1f, 0.1f);
				FillCapsule(C, PX, PY, PX + std::cos(Angle) * LeafLen, PY + std::sin(Angle) * LeafLen, LeafLen * 0.28f, LeafLen * 0.07f, SampleTones(WillowLeaves, Tone));
			}
			PrevX = PX;
			PrevY = PY;
		}
	}

	/** A weeping willow: short stout trunk, domed crown and a curtain of hanging wands. */
	void PaintWillow(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const float S = Rng.Range(0.92f, 1.06f);
		const float ForkX = X0 + Rng.Range(-40.f, 40.f);
		const float ForkZ = Rng.Range(-160.f, -60.f);
		const FCrown Crown{C.T(X0 + Rng.Range(-40.f, 40.f)), C.YOf(880.f), C.T(680.f * S), C.T(330.f * S)};
		std::vector<FLeafClump> Back;
		std::vector<FLeafClump> Front;
		ScatterCrown(Rng, Crown, C.T(95.f * S), C.T(150.f * S), 30, Back, Front);
		const FFoliageStyle Style{&WillowLeaves, 17.f, 0.25f, 0.45f};
		const float ShadeTop = Crown.Y - Crown.RY;
		const float ShadeBottom = Crown.Y + Crown.RY;

		struct FStrand
		{
			float X, Y, Out, Len, Sway, Light;
		};
		std::vector<FStrand> BackStrands;
		std::vector<FStrand> FrontStrands;
		for (int32_t I = 0; I < 140; ++I)
		{
			const float U = Rng.Range(-1.f, 1.f);
			const float X = Crown.X + U * Crown.RX * 0.85f;
			// Wands start anywhere from the top of the crown to a little below its middle.
			const float Y = Crown.Y - Crown.RY * std::sqrt(std::max(0.f, 1.f - U * U)) * Rng.Range(-0.25f, 0.75f);
			const float Len = C.T(Rng.Range(650.f, 1250.f) * (1.f - 0.3f * std::abs(U)));
			const bool bFront = Rng.Chance(0.55f);
			const float Light = (bFront ? Rng.Range(0.92f, 1.08f) : Rng.Range(0.68f, 0.82f)) * (1.f - 0.12f * U);
			(bFront ? FrontStrands : BackStrands).push_back(FStrand{X, Y, U * C.T(Rng.Range(150.f, 300.f)), Len, C.T(Rng.Range(-15.f, 45.f)), Light});
		}
		auto PaintStrands = [&C, &Rng](const std::vector<FStrand>& Strands)
		{
			for (const FStrand& Strand : Strands)
			{
				PaintWillowStrand(C, Rng, Strand.X, Strand.Y, Strand.Out, Strand.Len, Strand.Sway, Strand.Light);
			}
		};

		PaintFoliage(C, Back, Style, ShadeTop, ShadeBottom, Seed ^ 0xC1u);
		PaintStrands(BackStrands);
		const float TrunkR = C.T(120.f * S);
		PaintLimb(C, TrunkPath(Rng, C.T(X0), C.YOf(TreeBaseZ), C.T(ForkX), C.YOf(ForkZ), TrunkR * 1.2f, TrunkR * 0.8f, C.T(45.f)), EBark::Willow, 0.f, Seed ^ 0xC2u);
		PaintCrownLimbs(C, Rng, C.T(ForkX), C.YOf(ForkZ), TrunkR * 0.8f, Crown, 4, 0.3f, EBark::Willow, Seed ^ 0xC3u);
		PaintFoliage(C, Front, Style, ShadeTop, ShadeBottom, Seed ^ 0xC4u);
		PaintStrands(FrontStrands);
	}

	/** A pair of Lombardy poplars: tall narrow columns of foliage rising out of the top of the view. */
	void PaintPoplars(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const FFoliageStyle Style{&PoplarLeaves, 15.f, 0.26f, 0.45f};
		for (int32_t Tree = 0; Tree < 2; ++Tree)
		{
			const float CenterX = X0 + (Tree == 0 ? -160.f : 150.f) + Rng.Range(-25.f, 25.f);
			const float BottomZ = Rng.Range(-380.f, -230.f);
			const float TopZ = 1550.f;
			const float HalfW = Rng.Range(150.f, 180.f);
			const uint32_t TreeSeed = Seed + 59u * static_cast<uint32_t>(Tree);
			PaintLimb(C, TrunkPath(Rng, C.T(CenterX), C.YOf(TreeBaseZ), C.T(CenterX + Rng.Range(-15.f, 15.f)), C.YOf(BottomZ + 400.f), C.T(50.f), C.T(26.f), C.T(12.f)), EBark::Willow, 0.f, TreeSeed);

			std::vector<FLeafClump> Back;
			std::vector<FLeafClump> Front;
			std::vector<std::pair<float, FLeafClump>> Items;
			for (float Z = BottomZ + 60.f; Z < TopZ; Z += 55.f)
			{
				const float H = (Z - BottomZ) / (TopZ - BottomZ);
				// Widest a third of the way up, tapering to a point.
				const float Width = HalfW * std::pow(std::sin(std::min(1.f, H / 0.28f) * Tau * 0.25f), 0.6f) * (1.f - 0.7f * SmoothStep(0.28f, 1.f, H));
				Back.push_back(FLeafClump{C.T(CenterX), C.YOf(Z), C.T(std::max(40.f, Width * 0.85f)), 1.2f, 0.72f});
				for (int32_t K = 0; K < 3; ++K)
				{
					const float U = Rng.Range(-1.f, 1.f);
					const float R = Rng.Range(52.f, 82.f) * (0.55f + 0.45f * Width / HalfW);
					Items.emplace_back(std::abs(U), FLeafClump{C.T(CenterX + U * std::max(0.f, Width - R * 0.5f)), C.YOf(Z + Rng.Range(-20.f, 20.f)), C.T(R), 1.35f, Rng.Range(0.88f, 1.05f)});
				}
			}
			AppendBackToFront(Items, Front);
			PaintFoliage(C, Back, Style, C.YOf(TopZ), C.YOf(BottomZ), TreeSeed ^ 0xD1u);
			PaintFoliage(C, Front, Style, C.YOf(TopZ), C.YOf(BottomZ), TreeSeed ^ 0xD2u);
		}
	}

	/** A cherry tree in full blossom, petals drifting down from it on the breeze. */
	void PaintCherry(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const float S = Rng.Range(0.9f, 1.05f);
		const float ForkX = X0 + Rng.Range(-60.f, 60.f);
		const float ForkZ = Rng.Range(40.f, 140.f);
		const FCrown Crown{C.T(X0 + Rng.Range(-30.f, 60.f)), C.YOf(560.f), C.T(620.f * S), C.T(340.f * S)};
		std::vector<FLeafClump> Leaves;
		std::vector<FLeafClump> Blossoms;
		ScatterCrown(Rng, Crown, C.T(80.f * S), C.T(130.f * S), 30, Leaves, Blossoms);
		// Young leaves peeking out between the flowers.
		for (size_t I = 0; I < Blossoms.size(); I += 5)
		{
			FLeafClump Green = Blossoms[I];
			Green.R *= 0.8f;
			Leaves.push_back(Green);
		}
		const float ShadeTop = Crown.Y - Crown.RY;
		const float ShadeBottom = Crown.Y + Crown.RY;

		PaintFoliage(C, Leaves, FFoliageStyle{&CherryLeaves, 18.f, 0.25f, 0.3f}, ShadeTop, ShadeBottom, Seed ^ 0xE1u);
		const float TrunkR = C.T(76.f * S);
		PaintLimb(C, TrunkPath(Rng, C.T(X0), C.YOf(TreeBaseZ), C.T(ForkX), C.YOf(ForkZ), TrunkR * 1.15f, TrunkR * 0.8f, C.T(70.f)), EBark::Cherry, 0.f, Seed ^ 0xE2u);
		PaintCrownLimbs(C, Rng, C.T(ForkX), C.YOf(ForkZ), TrunkR * 0.8f, Crown, 5, 1.f, EBark::Cherry, Seed ^ 0xE3u);
		PaintFoliage(C, Blossoms, FFoliageStyle{&Blossom, 16.f, 0.3f, 0.6f}, ShadeTop, ShadeBottom, Seed ^ 0xE4u);

		for (int32_t I = 0; I < 320; ++I)
		{
			const float Fall = std::pow(Rng.F(), 1.7f) * C.T(1300.f);
			const float PX = Crown.X + Rng.Range(-1.1f, 1.1f) * Crown.RX + Fall * 0.35f;
			const float PY = Crown.Y + Crown.RY * 0.5f + Fall;
			const float Size = C.T(Rng.Range(4.f, 7.5f)) * 0.5f;
			const float Angle = Rng.Range(0.f, Tau);
			FillCapsule(C, PX - std::cos(Angle) * Size, PY - std::sin(Angle) * Size, PX + std::cos(Angle) * Size, PY + std::sin(Angle) * Size, Size * 0.9f, Size * 0.6f, Blossom.Tone[Rng.IRange(2, 4)], 0.92f);
		}
	}

	/** A Scots pine: tall bare trunk turning orange near the top, crooked branches holding flat pads of needles. */
	void PaintScotsPine(FCanvas& C, FRng& Rng, float X0, uint32_t Seed)
	{
		const float S = Rng.Range(0.95f, 1.05f);
		const float TopZ = 1550.f;
		const std::vector<FLimbNode> Trunk = TrunkPath(Rng, C.T(X0), C.YOf(TreeBaseZ), C.T(X0 + Rng.Range(40.f, 120.f)), C.YOf(TopZ), C.T(66.f * S), C.T(12.f), C.T(60.f), 16);
		std::vector<std::vector<FLimbNode>> Branches;
		std::vector<FLeafClump> Back;
		std::vector<FLeafClump> Front;
		const int32_t Levels = 8;
		float Side = Rng.Chance(0.5f) ? -1.f : 1.f;
		for (int32_t Level = 0; Level < Levels; ++Level)
		{
			const float BranchZ = Lerp(520.f, 1380.f, (static_cast<float>(Level) + Rng.Range(0.f, 0.6f)) / static_cast<float>(Levels));
			const FLimbNode Start = LimbPoint(Trunk, (BranchZ - TreeBaseZ) / (TopZ - TreeBaseZ));
			const float Length = C.T(Rng.Range(230.f, 460.f) * S * (1.f - 0.35f * static_cast<float>(Level) / static_cast<float>(Levels)));
			const float EndX = Start.X + Side * Length;
			const float EndY = Start.Y - C.T(Rng.Range(40.f, 160.f));
			// Sags first, then turns up.
			Branches.push_back(CurvedLimb(Rng, Start.X, Start.Y, Lerp(Start.X, EndX, 0.55f), Start.Y + C.T(30.f), EndX, EndY, Start.R * 0.5f, Start.R * 0.2f, C.T(6.f), 8));

			// A flat pad of needles over the end of the branch, domed in the middle.
			const float HalfW = C.T(Rng.Range(170.f, 280.f) * S);
			const float PadX = EndX + Side * HalfW * 0.25f;
			const bool bBehind = Rng.Chance(0.3f);
			const float Dim = bBehind ? 0.75f : 1.f;
			std::vector<FLeafClump>& Pad = bBehind ? Back : Front;
			const int32_t Count = Rng.IRange(5, 7);
			for (int32_t K = 0; K < Count; ++K)
			{
				const float U = Lerp(-1.f, 1.f, (static_cast<float>(K) + Rng.Range(0.2f, 0.8f)) / static_cast<float>(Count));
				Pad.push_back(FLeafClump{PadX + U * HalfW, EndY - (1.f - U * U) * C.T(35.f) + C.T(Rng.Range(-12.f, 12.f)), C.T(Rng.Range(70.f, 110.f) * S), Rng.Range(0.45f, 0.6f), Rng.Range(0.9f, 1.05f) * Dim});
			}
			for (int32_t K = 0; K < 2; ++K)
			{
				Pad.push_back(FLeafClump{PadX + Rng.Range(-0.5f, 0.5f) * HalfW, EndY - C.T(Rng.Range(45.f, 70.f)), C.T(Rng.Range(55.f, 75.f) * S), 0.55f, Rng.Range(0.95f, 1.08f) * Dim});
			}
			if (Rng.Chance(0.75f))
			{
				Side = -Side;
			}
		}
		const FLimbNode Top = LimbPoint(Trunk, 0.97f);
		for (int32_t K = 0; K < 5; ++K)
		{
			Front.push_back(FLeafClump{Top.X + C.T(Rng.Range(-160.f, 160.f)), Top.Y + C.T(Rng.Range(-40.f, 60.f)), C.T(Rng.Range(60.f, 90.f)), 0.6f, Rng.Range(0.95f, 1.05f)});
		}

		const FFoliageStyle Style{&PineNeedles, 11.f, 0.32f, 0.7f};
		PaintFoliage(C, Back, Style, C.YOf(TopZ), C.YOf(500.f), Seed ^ 0xF1u);
		PaintLimb(C, Trunk, EBark::Pine, 0.f, Seed ^ 0xF2u);
		for (size_t I = 0; I < Branches.size(); ++I)
		{
			PaintLimb(C, Branches[I], EBark::Pine, 0.f, Seed + 31u * static_cast<uint32_t>(I));
		}
		PaintFoliage(C, Front, Style, C.YOf(TopZ), C.YOf(500.f), Seed ^ 0xF3u);
	}

	/** Gives fully transparent texels next to painted ones their neighbours' colour, so texture filtering does not tint the outlines. */
	void BleedEdges(FCanvas& C)
	{
		const int32_t Offsets[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
		for (int32_t Y = 0; Y < C.H; ++Y)
		{
			for (int32_t X = 0; X < C.W; ++X)
			{
				float* P = &C.Px[(static_cast<size_t>(Y) * C.W + X) * 4];
				if (P[3] > 0.f)
				{
					continue;
				}
				// Only painted neighbours count, and those are never changed here, so this can work in place.
				float Sum[3] = {0.f, 0.f, 0.f};
				float Weight = 0.f;
				for (const int32_t* Offset : Offsets)
				{
					const int32_t NX = C.Column(X + Offset[0]);
					const int32_t NY = Y + Offset[1];
					if (NX < 0 || NY < 0 || NY >= C.H)
					{
						continue;
					}
					const float* Q = &C.Px[(static_cast<size_t>(NY) * C.W + NX) * 4];
					Sum[0] += Q[0] * Q[3];
					Sum[1] += Q[1] * Q[3];
					Sum[2] += Q[2] * Q[3];
					Weight += Q[3];
				}
				if (Weight > 0.f)
				{
					P[0] = Sum[0] / Weight;
					P[1] = Sum[1] / Weight;
					P[2] = Sum[2] / Weight;
				}
			}
		}
	}

	void PaintFrontTrees(FCanvas& C, uint32_t Seed)
	{
		enum class ETree : int32_t
		{
			Oak,
			Birches,
			Willow,
			Poplars,
			Cherry,
			Pine
		};
		struct FGroup
		{
			ETree Kind;
			/** Room the group takes, in plane units. */
			float Width;
		};
		std::vector<FGroup> Groups = {{ETree::Oak, 1550.f}, {ETree::Birches, 1250.f}, {ETree::Willow, 1400.f}, {ETree::Poplars, 700.f}, {ETree::Cherry, 1000.f}, {ETree::Pine, 900.f}};
		FRng Rng(Seed, 61);
		for (size_t I = Groups.size() - 1; I > 0; --I)
		{
			std::swap(Groups[I], Groups[static_cast<size_t>(Rng.IRange(0, static_cast<int32_t>(I)))]);
		}

		// Spread the groups round the tile with uneven gaps between them.
		const float TileUnits = static_cast<float>(C.W) / C.D;
		float Used = 0.f;
		float GapTotal = 0.f;
		std::vector<float> Gaps;
		for (const FGroup& Group : Groups)
		{
			Used += Group.Width;
			Gaps.push_back(Rng.Range(0.6f, 1.4f));
			GapTotal += Gaps.back();
		}
		const float Spare = std::max(0.f, TileUnits - Used);
		float Cursor = Rng.Range(0.f, TileUnits);
		for (size_t I = 0; I < Groups.size(); ++I)
		{
			const float Center = Cursor + Groups[I].Width * 0.5f;
			const uint32_t GroupSeed = HashU(Seed + 977u * (static_cast<uint32_t>(Groups[I].Kind) + 1u));
			FRng GroupRng(GroupSeed, 3);
			switch (Groups[I].Kind)
			{
			case ETree::Oak: PaintOak(C, GroupRng, Center, GroupSeed); break;
			case ETree::Birches: PaintBirches(C, GroupRng, Center, GroupSeed); break;
			case ETree::Willow: PaintWillow(C, GroupRng, Center, GroupSeed); break;
			case ETree::Poplars: PaintPoplars(C, GroupRng, Center, GroupSeed); break;
			case ETree::Cherry: PaintCherry(C, GroupRng, Center, GroupSeed); break;
			case ETree::Pine:
			default: PaintScotsPine(C, GroupRng, Center, GroupSeed); break;
			}
			PaintUndergrowth(C, GroupRng, Center, Groups[I].Width * 0.4f, GroupSeed ^ 0x77u);
			Cursor += Groups[I].Width + Spare * Gaps[I] / GapTotal;
		}
		BleedEdges(C);
	}

	void ToBGRA8(const FCanvas& C, std::vector<uint8_t>& Out)
	{
		Out.resize(static_cast<size_t>(C.W) * C.H * 4);
		for (int32_t Y = 0; Y < C.H; ++Y)
		{
			for (int32_t X = 0; X < C.W; ++X)
			{
				const size_t I = static_cast<size_t>(Y) * C.W + X;
				const float* P = &C.Px[I * 4];
				// Triangular dither keeps the long sky gradients free of banding.
				const uint32_t H = HashU(static_cast<uint32_t>(I) * 0x9E3779B1U + 0x1234567U);
				const float Dither = (ToUnit(H) + ToUnit(HashU(H)) - 1.f) * 0.5f;
				auto Quantize = [Dither](float V) { return static_cast<uint8_t>(std::min(255.f, std::max(0.f, std::floor(V * 255.f + 0.5f + Dither)))); };
				Out[I * 4 + 0] = Quantize(P[2]);
				Out[I * 4 + 1] = Quantize(P[1]);
				Out[I * 4 + 2] = Quantize(P[0]);
				Out[I * 4 + 3] = static_cast<uint8_t>(std::min(255.f, std::max(0.f, std::floor(P[3] * 255.f + 0.5f))));
			}
		}
	}
} // namespace

const char* GetLayerName(ELayer Layer)
{
	switch (Layer)
	{
	case ELayer::Sky: return "Sky";
	case ELayer::Clouds: return "Clouds";
	case ELayer::Mountains: return "Mountains";
	case ELayer::FarHills: return "FarHills";
	case ELayer::Farmland: return "Farmland";
	case ELayer::Meadow: return "Meadow";
	case ELayer::Foreground: return "Foreground";
	case ELayer::FrontTrees: return "FrontTrees";
	default: return "Unknown";
	}
}

FLayerSpec GetLayerSpec(ELayer Layer)
{
	// Each band reaches down far enough to stay hidden behind the next nearer layer's crest.
	FLayerSpec Spec;
	switch (Layer)
	{
	case ELayer::Sky:
		Spec.Width = 1024;
		Spec.Height = 1024;
		Spec.TexelsPerUnit = 0.3f;
		Spec.TopZ = 1706.f;
		Spec.LeftX = -1706.f;
		Spec.bTileX = false;
		Spec.bExtendUp = true;
		Spec.bExtendDown = true;
		break;
	case ELayer::Clouds:
		Spec.Width = 4096;
		Spec.Height = 512;
		Spec.TexelsPerUnit = 0.5f;
		Spec.TopZ = 1300.f;
		break;
	case ELayer::Mountains:
		Spec.Width = 4096;
		Spec.Height = 256;
		Spec.TexelsPerUnit = 0.5f;
		Spec.TopZ = 860.f;
		break;
	case ELayer::FarHills:
		Spec.Width = 4096;
		Spec.Height = 256;
		Spec.TexelsPerUnit = 1.f;
		Spec.TopZ = 580.f;
		break;
	case ELayer::Farmland:
		Spec.Width = 4096;
		Spec.Height = 512;
		Spec.TexelsPerUnit = 1.f;
		Spec.TopZ = 520.f;
		break;
	case ELayer::Meadow:
		Spec.Width = 4096;
		Spec.Height = 1024;
		Spec.TexelsPerUnit = 1.f;
		Spec.TopZ = 400.f;
		break;
	case ELayer::Foreground:
		Spec.Width = 4096;
		Spec.Height = 1024;
		Spec.TexelsPerUnit = 1.f;
		Spec.TopZ = -150.f;
		Spec.bExtendDown = true;
		break;
	case ELayer::FrontTrees:
	default:
		// Tall enough for the crowns to leave the top of the view at 4:3, the trunks carry on below it.
		Spec.Width = 4096;
		Spec.Height = 1024;
		Spec.TexelsPerUnit = 0.42f;
		Spec.TopZ = 1250.f;
		Spec.bExtendDown = true;
		break;
	}
	return Spec;
}

void PaintLayer(ELayer Layer, uint32_t Seed, std::vector<uint8_t>& OutBGRA)
{
	const FLayerSpec Spec = GetLayerSpec(Layer);
	const uint32_t LayerSeed = HashU(Seed * 31U + static_cast<uint32_t>(Layer) * 0x5bd1e995U);
	switch (Layer)
	{
	case ELayer::Sky:
	{
		FCanvas C(Spec, SkyHorizon, 1.f);
		PaintSky(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::Clouds:
	{
		FCanvas C(Spec, CloudLight, 0.f);
		PaintClouds(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::Mountains:
	{
		FCanvas C(Spec, Mix(FRGB{0.56f, 0.64f, 0.78f}, HazeColor, 0.4f), 0.f);
		PaintMountains(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::FarHills:
	{
		FCanvas C(Spec, Mix(FRGB{0.47f, 0.64f, 0.47f}, HazeColor, 0.4f), 0.f);
		PaintFarHills(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::Farmland:
	{
		FCanvas C(Spec, FRGB{0.4f, 0.55f, 0.3f}, 0.f);
		PaintFarmland(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::Meadow:
	{
		FCanvas C(Spec, FRGB{0.4f, 0.6f, 0.25f}, 0.f);
		PaintMeadow(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	case ELayer::Foreground:
	{
		FCanvas C(Spec, FRGB{0.45f, 0.7f, 0.25f}, 0.f);
		PaintForeground(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	default:
	{
		FCanvas C(Spec, FRGB{0.25f, 0.42f, 0.14f}, 0.f);
		PaintFrontTrees(C, LayerSeed);
		ToBGRA8(C, OutBGRA);
		break;
	}
	}
}

void Downsample(const std::vector<uint8_t>& Src, int32_t SrcWidth, int32_t SrcHeight, std::vector<uint8_t>& Dst, int32_t& OutWidth, int32_t& OutHeight)
{
	OutWidth = std::max(1, SrcWidth / 2);
	OutHeight = std::max(1, SrcHeight / 2);
	Dst.resize(static_cast<size_t>(OutWidth) * OutHeight * 4);
	for (int32_t Y = 0; Y < OutHeight; ++Y)
	{
		for (int32_t X = 0; X < OutWidth; ++X)
		{
			float Sum[3] = {0.f, 0.f, 0.f};
			float Plain[3] = {0.f, 0.f, 0.f};
			float AlphaSum = 0.f;
			for (int32_t SY = 0; SY < 2; ++SY)
			{
				for (int32_t SX = 0; SX < 2; ++SX)
				{
					const int32_t PX = std::min(X * 2 + SX, SrcWidth - 1);
					const int32_t PY = std::min(Y * 2 + SY, SrcHeight - 1);
					const uint8_t* P = &Src[(static_cast<size_t>(PY) * SrcWidth + PX) * 4];
					const float A = P[3];
					for (int32_t Ch = 0; Ch < 3; ++Ch)
					{
						Sum[Ch] += P[Ch] * A;
						Plain[Ch] += P[Ch];
					}
					AlphaSum += A;
				}
			}
			uint8_t* D = &Dst[(static_cast<size_t>(Y) * OutWidth + X) * 4];
			for (int32_t Ch = 0; Ch < 3; ++Ch)
			{
				const float V = AlphaSum > 0.f ? Sum[Ch] / AlphaSum : Plain[Ch] * 0.25f;
				D[Ch] = static_cast<uint8_t>(std::min(255.f, V + 0.5f));
			}
			D[3] = static_cast<uint8_t>(std::min(255.f, AlphaSum * 0.25f + 0.5f));
		}
	}
}
} // namespace CountrysidePainter
