// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include <cstdint>
#include <functional>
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

		/** Number of horse rows, and the height of the ground each one walks on, nearest row first, evenly spaced. */
		constexpr int32_t NumRows = 5;
		constexpr float RowGroundZ[NumRows] = {-700.f, -510.f, -320.f, -130.f, 60.f};

		/** Ground of the horses that walk at their base speed; nearer ones walk faster, farther ones slower. */
		constexpr float BaseSpeedGroundZ = -290.f;

		/** Height of a horse sprite at scale 1, and the drop from its origin to its hooves. */
		constexpr float HorseHeight = 980.f;
		constexpr float HorseFootDrop = 480.f;

		/** Height of an average tree, in horse heights. */
		constexpr float TreeOverHorse = 2.8f;
	}

	/**
	 * The field: grass, plants, bushes and trees standing on the ground between the far edge and the camera, each
	 * drawn on its own and scrolling at the speed of the ground under its foot.
	 */
	namespace Field
	{
		/**
		 * Scrolling speed, over the scenery's base speed, of something standing on the ground at height Z. A camera moving
		 * sideways sees each thing move in step with its scale: the far edge barely moves, the bottom of the view fastest.
		 * The nearest horse row's ground keeps the speed its layer had before.
		 */
		constexpr float SpeedPerScale = 1.045f;
		constexpr float ParallaxAt(float Z) { return SpeedPerScale * Ground::ScaleAt(Z); }

		/** Height of the far edge of the ground, where the hills begin. The ground layer scrolls at the speed found there. */
		constexpr float FarEdgeZ = 440.f;

		/** The field repeats every Period plane units at every height. Wider than the view and its widest tree. */
		constexpr float Period = 6000.f;
	}

	enum class ELayer : int32_t
	{
		Sky,
		Clouds,
		Mountains,
		FarHills,
		/** Bare ground of the field, from its far edge down past the bottom of the view; what grows on it is drawn apart. */
		FieldGround,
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

	/** A picture in one of the field's atlas pages. */
	struct FFieldSprite
	{
		int32_t Page = 0;
		/** Texel rectangle in the page. */
		int32_t X = 0;
		int32_t Y = 0;
		int32_t W = 0;
		int32_t H = 0;
		/** Where the thing touches the ground, in texels from the rectangle's top-left corner. */
		float FootX = 0.f;
		float FootY = 0.f;
	};

	/** One thing standing in the field. */
	struct FFieldItem
	{
		int32_t Sprite = 0;
		/** Plane X of its foot before the field has scrolled, in [0, Field::Period). */
		float X = 0.f;
		/** Plane Z of its foot. Sets its scrolling speed and its place in the drawing order. */
		float BaseZ = 0.f;
		/** Plane units per sprite texel. */
		float UnitsPerTexel = 1.f;
		/** Drawn mirrored. */
		bool bFlip = false;
		/** Lies flat on the ground (patches of turf): drawn before everything that stands. */
		bool bFlat = false;
	};

	struct FFieldArt
	{
		/** Atlas pages, BGRA8 like the layers, all PageWidth wide. */
		int32_t PageWidth = 0;
		std::vector<int32_t> PageHeights;
		std::vector<std::vector<uint8_t>> Pages;
		std::vector<FFieldSprite> Sprites;
		/** Flat items first, then the standing ones; each group from far to near (decreasing BaseZ). */
		std::vector<FFieldItem> Items;
	};

	/** Runs Fn(0) .. Fn(Count - 1), possibly at the same time on several threads. */
	using FParallelFor = std::function<void(int32_t Count, const std::function<void(int32_t)>& Fn)>;

	/** Paints the field's pictures and lays the field out. */
	void PaintField(uint32_t Seed, const FParallelFor& ParallelFor, FFieldArt& Out);

	/** Builds the next mip level of a BGRA8 image (alpha-weighted 2x2 box filter). */
	void Downsample(const std::vector<uint8_t>& Src, int32_t SrcWidth, int32_t SrcHeight, std::vector<uint8_t>& Dst, int32_t& OutWidth, int32_t& OutHeight);
}
