// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include <cstdint>
#include <vector>

/**
 * Procedural painter for the parallax countryside backdrop.
 *
 * Plain C++ with no engine dependency, so the art can also be rendered by a small standalone
 * program to preview it outside the editor.
 *
 * Layout is expressed in "plane units": Unreal units measured on the gameplay plane (the plane the
 * horses run on), X to the right of the screen, Z up, origin at the gameplay plane origin.
 * The default camera sees X in [-1500, 1500] and, at 16:9, Z in [-844, 844].
 */
namespace CountrysidePainter
{
	/**
	 * Ground perspective shared by the scenery and the horses. Whatever stands on the ground lower on the screen
	 * is nearer, so it is drawn bigger: its scale grows in step with its fall below the horizon.
	 */
	namespace Ground
	{
		/** Height of the horizon, where the far wood meets the hills. */
		constexpr float HorizonZ = 520.f;
		/** Fall below the horizon over which the scale grows by 1. */
		constexpr float ScaleDepth = 1770.f;

		/** Scale of a horse, or of the scenery, standing on the ground at height Z. */
		constexpr float ScaleAt(float Z) { return Z < HorizonZ ? (HorizonZ - Z) / ScaleDepth : 0.f; }

		/** Number of horse rows, and the height of the ground each one walks on, nearest row first. */
		constexpr int32_t NumRows = 3;
		constexpr float RowGroundZ[NumRows] = {-700.f, -290.f, 60.f};

		/** Height of a horse sprite at scale 1, and the drop from its origin to its hooves. */
		constexpr float HorseHeight = 980.f;
		constexpr float HorseFootDrop = 480.f;

		/** Height of an average tree, in horse heights. */
		constexpr float TreeOverHorse = 2.8f;
	}

	enum class ELayer : int32_t
	{
		Sky,
		Clouds,
		Mountains,
		FarHills,
		/** Far wood (the band where the fields used to be). */
		Farmland,
		/** Woodland slope (the band where the meadow used to be). */
		Meadow,
		/** Wooded crest just below the second horse row from the top. */
		Woods,
		/** Grove of bigger trees just below the second horse row from the bottom. */
		Grove,
		/** Grassy strip just below the bottom horse row. */
		Foreground,
		/** Large trees right in front of the camera, drawn over the action. */
		FrontTrees,
		Count
	};

	struct FLayerSpec
	{
		/** Texture size in texels (powers of two). */
		int32_t Width = 0;
		int32_t Height = 0;
		/** Texels per plane unit. */
		float TexelsPerUnit = 1.0f;
		/** Plane Z of the top edge of the texture. */
		float TopZ = 0.0f;
		/** Plane X of the left edge of the texture (only meaningful for layers that do not tile). */
		float LeftX = 0.0f;
		/** Repeats horizontally (and can therefore scroll). */
		bool bTileX = true;
		/** The layer keeps covering the view above / below its band (the edge row is repeated). */
		bool bExtendUp = false;
		bool bExtendDown = false;

		float WidthUnits() const { return Width / TexelsPerUnit; }
		float HeightUnits() const { return Height / TexelsPerUnit; }
		float BottomZ() const { return TopZ - HeightUnits(); }
	};

	const char* GetLayerName(ELayer Layer);
	FLayerSpec GetLayerSpec(ELayer Layer);

	/** Paints one layer: Width * Height texels, BGRA8, sRGB, straight alpha, top row first. */
	void PaintLayer(ELayer Layer, uint32_t Seed, std::vector<uint8_t>& OutBGRA);

	/** Builds the next mip level of a BGRA8 image (alpha-weighted 2x2 box filter). */
	void Downsample(const std::vector<uint8_t>& Src, int32_t SrcWidth, int32_t SrcHeight, std::vector<uint8_t>& Dst, int32_t& OutWidth, int32_t& OutHeight);
}
