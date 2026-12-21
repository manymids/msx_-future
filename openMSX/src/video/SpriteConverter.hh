/*
TODO:
- Implement sprite pixels in Graphic 5.
*/

#ifndef SPRITECONVERTER_HH
#define SPRITECONVERTER_HH

#include "SpriteChecker.hh"

#include "DisplayMode.hh"

#include "narrow.hh"

#include <algorithm>
#include <array>
#include <cstdint>
#include <ranges>
#include <span>

namespace openmsx {

/** Utility class for converting VRAM contents to host pixels.
  */
class SpriteConverter
{
public:
	using Pixel = uint32_t;

	// TODO: Move some methods to .cc?

	/** Constructor.
	  * After construction, also call the various set methods to complete
	  * initialisation.
	  * @param spriteChecker_ Delivers the sprite data to be rendered.
	  * @param pal The initial palette. Can later be changed via setPallette().
	  */
	explicit SpriteConverter(SpriteChecker& spriteChecker_,
	                         std::span<const Pixel, 16> pal)
		: spriteChecker(spriteChecker_)
		, palette(pal)
	{
	}

	/** Update the transparency setting.
	  * @param enabled The new value.
	  */
	void setTransparency(bool enabled)
	{
		transparency = enabled;
	}

	/** Notify SpriteConverter of a display mode change.
	  * @param newMode The new display mode.
	  */
	void setDisplayMode(DisplayMode newMode)
	{
		mode = newMode;
	}

	/** Set palette to use for converting sprites.
	  * This palette is stored by reference, so any modifications to it
	  * will be used while drawing.
	  * @param newPalette 16-entry array containing the sprite palette.
	  */
	void setPalette(std::span<const Pixel, 16> newPalette)
	{
		palette = newPalette;
	}

	/** V9968: set the host colors of the 256-entry palette (used for
	  * the palette sets of sprite mode 2 with EPAL=1 and sprite mode 3).
	  * Stored by reference.
	  */
	void setExtendedPalette(std::span<const Pixel, 256> newPalette)
	{
		paletteExt = newPalette.data();
	}

	/** V9968: is the extended palette (EPAL) active? */
	void setExtendedPaletteMode(bool epal)
	{
		extPaletteMode = epal;
	}

	/** Palette (16 entries) to use for the given palette set. */
	[[nodiscard]] std::span<const Pixel, 16> getPaletteFor(uint8_t paletteSet) const
	{
		if (!extPaletteMode) return palette;
		return std::span<const Pixel, 16>(paletteExt + paletteSet * 16, 16);
	}

	static bool clipPattern(int& x, SpriteChecker::SpritePattern& pattern,
	                        int minX, int maxX)
	{
		if (int before = minX - x; before > 0) {
			if (before >= 32) {
				// 32 pixels before minX -> not visible
				return false;
			}
			pattern <<= before;
			x = minX;
		}
		if (int after = maxX - x; after < 32) {
			// close to maxX (or past)
			if (after <= 0) {
				// past maxX -> not visible
				return false;
			}
			auto mask = narrow_cast<int>(0x8000'0000);
			pattern &= (mask >> (after - 1));
		}
		return true; // visible
	}

	/** Draw sprites in sprite mode 1.
	  * @param absLine Absolute line number.
	  *     Range is [0..262) for NTSC and [0..313) for PAL.
	  * @param minX Minimum X coordinate to draw (inclusive).
	  * @param maxX Maximum X coordinate to draw (exclusive).
	  * @param pixelPtr Pointer to memory to draw to.
	  */
	void drawMode1(int absLine, int minX, int maxX, std::span<Pixel> pixelPtr) const
	{
		// Determine sprites visible on this line.
		auto visibleSprites = spriteChecker.getSprites(absLine);
		// Optimisation: return at once if no sprites on this line.
		// Lines without any sprites are very common in most programs.
		if (visibleSprites.empty()) return;

		// Render using overdraw.
		for (const auto& si : std::views::reverse(visibleSprites)) {
			// Get sprite info.
			Pixel colIndex = si.colorAttrib & 0x0F;
			// Don't draw transparent sprites in sprite mode 1.
			// Verified on real V9958: TP bit also has effect in
			// sprite mode 1.
			if (colIndex == 0 && transparency) continue;
			Pixel color = palette[colIndex];
			SpriteChecker::SpritePattern pattern = si.pattern;
			int x = si.x;
			// Clip sprite pattern to render range.
			if (!clipPattern(x, pattern, minX, maxX)) continue;
			// Convert pattern to pixels.
			Pixel* p = &pixelPtr[x];
			while (pattern) {
				// Draw pixel if sprite has a dot.
				if (pattern & 0x8000'0000) {
					*p = color;
				}
				// Advancing behaviour.
				pattern <<= 1;
				p++;
			}
		}
	}

	/** Draw sprites in sprite mode 2.
	  * Make sure the pixel pointers point to a large enough memory area:
	  * 256 pixels for ZOOM_256 and ZOOM_REAL in 256-pixel wide modes;
	  * 512 pixels for ZOOM_REAL in 512-pixel wide modes.
	  * @param absLine Absolute line number.
	  *     Range is [0..262) for NTSC and [0..313) for PAL.
	  * @param minX Minimum X coordinate to draw (inclusive).
	  * @param maxX Maximum X coordinate to draw (exclusive).
	  * @param pixelPtr Pointer to memory to draw to.
	  */
	template<unsigned MODE>
	void drawMode2(int absLine, int minX, int maxX, std::span<Pixel> pixelPtr) const
	{
		// Determine sprites visible on this line.
		auto visibleSprites = spriteChecker.getSprites(absLine);
		// Optimisation: return at once if no sprites on this line.
		// Lines without any sprites are very common in most programs.
		if (visibleSprites.empty()) return;
		std::span visibleSpritesWithSentinel{visibleSprites.data(),
		                                     visibleSprites.size() +1};

		// Sprites with CC=1 are only visible if preceded by a sprite
		// with CC=0. Therefor search for first sprite with CC=0.
		int first = 0;
		do {
			if ((visibleSprites[first].colorAttrib & 0x40) == 0) [[likely]] {
				break;
			}
			++first;
		} while (first < int(visibleSprites.size()));
		for (int i = narrow<int>(visibleSprites.size() - 1); i >= first; --i) {
			const SpriteChecker::SpriteInfo& info = visibleSprites[i];
			int x = info.x;
			SpriteChecker::SpritePattern pattern = info.pattern;
			// Clip sprite pattern to render range.
			if (!clipPattern(x, pattern, minX, maxX)) continue;
			uint8_t c = info.colorAttrib & 0x0F;
			if (c == 0 && transparency) continue;
			auto pal = getPaletteFor(info.paletteSet); // V9968 EPAL
			while (pattern) {
				if (pattern & 0x8000'0000) {
					uint8_t color = c;
					// Merge in any following CC=1 sprites.
					for (int j = i + 1; /*sentinel*/; ++j) {
						const SpriteChecker::SpriteInfo& info2 =
							visibleSpritesWithSentinel[j];
						if (!(info2.colorAttrib & 0x40)) break;
						unsigned shift2 = x - info2.x;
						if ((shift2 < 32) &&
						   ((info2.pattern << shift2) & 0x8000'0000)) {
							color |= info2.colorAttrib & 0x0F;
						}
					}
					if constexpr (MODE == DisplayMode::GRAPHIC5) {
						Pixel pixL = pal[color >> 2];
						Pixel pixR = pal[color & 3];
						pixelPtr[x * 2 + 0] = pixL;
						pixelPtr[x * 2 + 1] = pixR;
					} else {
						Pixel pix = pal[color];
						if constexpr (MODE == DisplayMode::GRAPHIC6) {
							pixelPtr[x * 2 + 0] = pix;
							pixelPtr[x * 2 + 1] = pix;
						} else {
							pixelPtr[x] = pix;
						}
					}
				}
				++x;
				pattern <<= 1;
			}
		}
	}

	/** Draw sprites in (V9968) sprite mode 3: 4 bits per dot, scaling,
	  * flipping, translucency (blending with the already drawn
	  * background) and palette sets.
	  * @param absLine Absolute line number.
	  * @param minX Minimum X coordinate to draw (inclusive), in sprite
	  *             coordinates (0..256).
	  * @param maxX Maximum X coordinate to draw (exclusive).
	  * @param pixelPtr Pointer to memory to draw to (contains the
	  *                 background, which is needed for translucency).
	  * @param wide 512 pixel wide display mode (Graphic 5/6): each sprite
	  *             dot is 2 pixels wide.
	  * @param graphic5 In Graphic 5 the left and right half of a sprite
	  *                 dot use the upper/lower 2 bits of the color code.
	  */
	void drawMode3(int absLine, int minX, int maxX, std::span<Pixel> pixelPtr,
	               bool wide, bool graphic5) const
	{
		auto visibleSprites = spriteChecker.getSprites3(absLine);
		if (visibleSprites.empty()) return;
		minX = std::max(minX, 0);
		maxX = std::min(maxX, 256);
		if (minX >= maxX) return;

		// For each dot, the highest priority sprite with a non-zero
		// color code is displayed (blended with the background).
		std::array<uint8_t, 256> color;      // palette index
		std::array<uint8_t, 256> tp;         // translucency
		std::array<bool, 256> used = {};
		bool any = false;
		for (const auto& s : visibleSprites) {
			int x0 = std::max(minX, int(s.x));
			int x1 = std::min(maxX, int(s.x) + int(s.width));
			for (int x = x0; x < x1; ++x) {
				if (used[x]) continue;
				uint8_t c = s.dotAt(unsigned(x - s.x));
				if (c == 0) continue;
				used[x] = true;
				any = true;
				color[x] = uint8_t((s.paletteSet << 4) | c);
				tp[x] = s.transparency;
			}
		}
		if (!any) return;

		// SCREEN8 (Graphic 7, not YJK) with EPAL=0: the fixed 16 sprite
		// colors of the V9958, the palette set is ignored, translucency
		// still works (data book 6.4.4/7.4.3/7.4.7, RTL 2026-11-14).
		bool fixed16 = !extPaletteMode && (mode.getByte() == DisplayMode::GRAPHIC7);
		auto put = [&](Pixel& dst, uint8_t index, uint8_t t) {
			Pixel fg = fixed16 ? palette[index & 0x0F] : paletteExt[index];
			dst = (t == 0) ? fg : blend(fg, dst, t);
		};
		for (int x = minX; x < maxX; ++x) {
			if (!used[x]) continue;
			uint8_t c = color[x];
			if (!wide) {
				put(pixelPtr[x], c, tp[x]);
			} else if (graphic5) {
				put(pixelPtr[2 * x + 0], uint8_t((c & 0xF0) | ((c >> 2) & 3)), tp[x]);
				put(pixelPtr[2 * x + 1], uint8_t((c & 0xF0) | ((c >> 0) & 3)), tp[x]);
			} else {
				put(pixelPtr[2 * x + 0], c, tp[x]);
				put(pixelPtr[2 * x + 1], c, tp[x]);
			}
		}
	}

	/** V9968 translucency: t=1: 75% sprite + 25% background,
	  * t=2: 50/50, t=3: 25% sprite + 75% background. */
	[[nodiscard]] static Pixel blend(Pixel fg, Pixel bg, unsigned t)
	{
		unsigned wf = 4 - t;
		unsigned wb = t;
		Pixel result = 0;
		for (unsigned sh = 0; sh < 32; sh += 8) {
			unsigned f = (fg >> sh) & 0xFF;
			unsigned b = (bg >> sh) & 0xFF;
			result |= Pixel(((f * wf + b * wb) / 4) & 0xFF) << sh;
		}
		return result;
	}

private:
	SpriteChecker& spriteChecker;

	/** V9968: host colors of the 256-entry palette. */
	const Pixel* paletteExt = nullptr;
	bool extPaletteMode = false;

	/** The current sprite palette.
	  */
	std::span<const Pixel, 16> palette;

	/** VDP transparency setting (R#8, bit5).
	  */
	bool transparency;

	/** The current display mode.
	  */
	DisplayMode mode;
};

} // namespace openmsx

#endif
