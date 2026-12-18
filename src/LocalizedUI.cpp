/*
 * Seven Kingdoms: Ancient Adversaries / Ambition
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

//Filename    : LocalizedUI.cpp
//Description : Dynamic localized text overlays for bitmap-baked UI screens

#include <string.h>
#include <vector>

#include <ALL.h>
#include <OVGA.h>
#include <OVGABUF.h>
#include <OCOLTBL.h>
#include <OFONT.h>
#include <LocaleRes.h>
#include <LocalizedUI.h>
#include "gettext.h"

namespace {

static bool has_translation(const char *msgid)
{
	if( !msgid || !msgid[0] )
		return false;
	return strcmp(_(msgid), msgid) != 0;
}

static bool any_translated(const char * const *msgids, int count)
{
	for( int i = 0; i < count; i++ )
	{
		if( has_translation(msgids[i]) )
			return true;
	}
	return false;
}

// Overlap-safe rectangular texture tiling on a VgaBuf
static void tile_buf_rect(VgaBuf *buf, int x1, int y1, int x2, int y2,
                          int srcX, int srcY, int srcW, int srcH)
{
	if( !buf || srcW <= 0 || srcH <= 0 || x1 > x2 || y1 > y2 )
		return;

	unsigned char *pixels = (unsigned char *)buf->buf_ptr();
	int pitch = buf->buf_pitch();

	std::vector<unsigned char> patch(srcW * srcH);
	for( int r = 0; r < srcH; r++ )
		memcpy(&patch[r * srcW], pixels + (srcY + r) * pitch + srcX, srcW);

	for( int y = y1; y <= y2; y++ )
	{
		const unsigned char *srow = &patch[((y - y1) % srcH) * srcW];
		unsigned char *drow = pixels + y * pitch;
		for( int x = x1; x <= x2; x++ )
			drow[x] = srow[(x - x1) % srcW];
	}
}

static void draw_text_on_buf(VgaBuf *buf, Font &font, int x, int y, const char *text)
{
	VgaBuf *savedBuf = Vga::active_buf;
	char savedUseBack = Vga::use_back_buf;
	Vga::active_buf = buf;
	Vga::use_back_buf = 1;
	font.put(x, y, text);
	Vga::active_buf = savedBuf;
	Vga::use_back_buf = savedUseBack;
}

static void draw_centered_on_buf(VgaBuf *buf, Font &font, int x1, int y1, int x2, int y2, const char *text)
{
	VgaBuf *savedBuf = Vga::active_buf;
	char savedUseBack = Vga::use_back_buf;
	Vga::active_buf = buf;
	Vga::use_back_buf = 1;
	font.center_put(x1, y1, x2, y2, text);
	Vga::active_buf = savedBuf;
	Vga::use_back_buf = savedUseBack;
}

static void draw_para_on_buf(VgaBuf *buf, Font &font, int x1, int y1, int x2, int y2,
                             const char *text, int lineSpace, char justify)
{
	VgaBuf *savedBuf = Vga::active_buf;
	char savedUseBack = Vga::use_back_buf;
	Vga::active_buf = buf;
	Vga::use_back_buf = 1;
	font.put_paragraph(x1, y1, x2, y2, text, lineSpace, 1, 1, justify);
	Vga::active_buf = savedBuf;
	Vga::use_back_buf = savedUseBack;
}

static void draw_right_on_buf(VgaBuf *buf, Font &font, int x2, int y, const char *text)
{
	int tw = font.text_width(text);
	draw_text_on_buf(buf, font, x2 - tw, y, text);
}

static void patch_label(VgaBuf *buf, Font &font, int x1, int y1, int x2, int y2,
                        int srcX, int srcY, int srcW, int srcH,
                        const char *msgid, char justify = Font::LEFT_JUSTIFY)
{
	tile_buf_rect(buf, x1, y1, x2, y2, srcX, srcY, srcW, srcH);
	const char *text = _(msgid);
	if( justify == Font::CENTER_JUSTIFY )
	{
		draw_centered_on_buf(buf, font, x1, y1, x2, y2, text);
	}
	else if( justify == Font::RIGHT_JUSTIFY )
	{
		int ty = y1 + ((y2 - y1 + 1) - font.height()) / 2;
		draw_right_on_buf(buf, font, x2, ty, text);
	}
	else
	{
		int ty = y1 + ((y2 - y1 + 1) - font.height()) / 2;
		draw_text_on_buf(buf, font, x1, ty, text);
	}
}

static void patch_stone_button(VgaBuf *buf, Font &font, int x1, int y1, int x2, int y2,
                               int srcX, int srcY, int srcW, int srcH, const char *msgid)
{
	tile_buf_rect(buf, x1 + 4, y1 + 4, x2 - 4, y2 - 4, srcX, srcY, srcW, srcH);
	draw_centered_on_buf(buf, font, x1 + 4, y1 + 4, x2 - 4, y2 - 4, _(msgid));
}

struct BladeSpec
{
	int x1, y1, x2, y2;
	int srcX, srcW;
	const char *msgid;
};

static void patch_sword_bitmap(char *bitmapPtr, const BladeSpec *blades, int count, bool dimmed)
{
	if( !bitmapPtr )
		return;

	short bw = *((short *)bitmapPtr);
	short bh = *((short *)bitmapPtr + 1);
	unsigned char *pixels = (unsigned char *)(bitmapPtr + 4);

	for( int i = 0; i < count; i++ )
	{
		const BladeSpec &b = blades[i];
		int x1 = MAX(0, b.x1);
		int y1 = MAX(0, b.y1);
		int x2 = MIN((int)bw - 1, b.x2);
		int y2 = MIN((int)bh - 1, b.y2);
		int h = y2 - y1 + 1;

		// Sample clean brushed steel slice
		std::vector<unsigned char> slice(h * b.srcW);
		for( int y = y1; y <= y2; y++ )
			memcpy(&slice[(y - y1) * b.srcW], pixels + y * bw + b.srcX, b.srcW);

		// Tile steel across the English lettering
		for( int y = y1; y <= y2; y++ )
		{
			unsigned char *row = pixels + y * bw;
			const unsigned char *srow = &slice[(y - y1) * b.srcW];
			for( int x = x1; x <= x2; x++ )
				row[x] = srow[(x - x1) % b.srcW];
		}

		// Snapshot clean blade to detect newly painted glyph pixels for dimmed state
		std::vector<unsigned char> before;
		if( dimmed )
		{
			int w = x2 - x1 + 1;
			before.resize(w * h);
			for( int y = y1; y <= y2; y++ )
				memcpy(&before[(y - y1) * w], pixels + y * bw + x1, w);
		}

		// Render centered localized text directly into the bitmap buffer
		const char *text = _(b.msgid);
		Font &f = (h >= 19) ? font_bible : font_mid;
		int tw = f.text_width(text);
		int tx = x1 + ((x2 - x1 + 1) - tw) / 2;
		int ty = y1 + (h - f.height()) / 2;
		if( tx < x1 ) tx = x1;
		if( ty < 0 ) ty = 0;
		f.put_to_buffer((char *)pixels, bw, tx, ty, text);

		if( dimmed && vga.vga_color_table )
		{
			unsigned char *remap = vga.vga_color_table->get_table(-4);
			int w = x2 - x1 + 1;
			for( int y = y1; y <= y2; y++ )
			{
				for( int x = x1; x <= x2; x++ )
				{
					unsigned char &p = pixels[y * bw + x];
					if( p != before[(y - y1) * w + (x - x1)] )
						p = remap[p];
				}
			}
		}
	}
}

} // anonymous namespace


//--------- Main Menu Swords (SWRD-1 / 1B / 1C) ---------//

void localize_main_menu_swords(char *menuBitmap, char *brightBitmap, char *darkBitmap)
{
	static const BladeSpec blades[6] = {
		{  88,  27, 244,  46,  72, 16, N_("Single Player") },
		{  88,  81, 244, 100,  72, 16, N_("Multiplayer") },
		{  88, 139, 244, 157,  74, 16, N_("Encyclopedia") },
		{  88, 194, 244, 213,  74, 16, N_("Hall of Fame") },
		{ 110, 250, 215, 269,  74, 16, N_("Credits") },
		{ 122, 308, 204, 325, 100, 16, N_("Quit") },
	};
	static const char * const check[] = {
		"Single Player", "Multiplayer", "Encyclopedia", "Hall of Fame", "Credits", "Quit"
	};
	if( !any_translated(check, 6) )
		return;

	patch_sword_bitmap(menuBitmap,   blades, 6, false);
	patch_sword_bitmap(brightBitmap, blades, 6, false);
	patch_sword_bitmap(darkBitmap,   blades, 6, true);
}


//--------- Single Player Submenu Swords (SWRD-2 / SWRD-4) ---------//

void localize_single_player_swords(char *menuBitmap, char *brightBitmap, char *darkBitmap, int isSwrd4)
{
	static const BladeSpec blades2[5] = {
		{  88,  27, 240,  47,  70, 16, N_("Training") },
		{  88,  81, 240, 101,  72, 16, N_("New Game") },
		{  88, 138, 240, 156,  74, 16, N_("Load Game") },
		{  88, 194, 240, 212,  74, 16, N_("Scenario") },
		{ 118, 250, 208, 268, 100, 16, N_("Cancel") },
	};
	static const BladeSpec blades4[4] = {
		{  88,  28, 240,  48,  70, 16, N_("Training") },
		{  88,  78, 240,  98,  72, 16, N_("Scenario") },
		{  88, 132, 240, 151,  74, 16, N_("Load Game") },
		{ 118, 185, 208, 204, 100, 16, N_("Quit") },
	};
	static const char * const check[] = {
		"Training", "New Game", "Load Game", "Scenario", "Cancel", "Quit"
	};
	if( !any_translated(check, 6) )
		return;

	const BladeSpec *blades = isSwrd4 ? blades4 : blades2;
	int count = isSwrd4 ? 4 : 5;
	patch_sword_bitmap(menuBitmap,   blades, count, false);
	patch_sword_bitmap(brightBitmap, blades, count, false);
	patch_sword_bitmap(darkBitmap,   blades, count, true);
}


//--------- In-Game ESC Menu (GAMEMENU) ---------//

void localize_ingame_menu(VgaBuf *buf, int menuX1, int menuY1)
{
	static const char * const labels[8] = {
		N_("Options (O)"),
		N_("Save Game (S)"),
		N_("Load Game (L)"),
		N_("Training"),
		N_("Retire"),
		N_("Quit to Main Menu"),
		N_("Quit to Windows"),
		N_("Continue Game"),
	};
	if( !any_translated(labels, 8) )
		return;

	// Sample clean button stone texture from left interior of first button before patching
	const int srcX = menuX1 + 96;
	const int srcY = menuY1 + 98;
	const int srcW = 20;
	const int srcH = 22;

	unsigned char *pixels = (unsigned char *)buf->buf_ptr();
	int pitch = buf->buf_pitch();
	unsigned char tile[20 * 22];
	for( int r = 0; r < srcH; r++ )
		memcpy(tile + r * srcW, pixels + (srcY + r) * pitch + srcX, srcW);

	for( int b = 0; b < 8; b++ )
	{
		int bx1 = menuX1 + 90;
		int by1 = menuY1 + 93 + b * 34;
		int bx2 = bx1 + 170 - 1;
		int by2 = by1 + 34 - 1;

		for( int y = by1 + 5; y <= by2 - 5; y++ )
		{
			const unsigned char *srow = tile + ((y - (by1 + 5)) % srcH) * srcW;
			unsigned char *drow = pixels + y * pitch;
			for( int x = bx1 + 5; x <= bx2 - 5; x++ )
				drow[x] = srow[(x - (bx1 + 5)) % srcW];
		}

		draw_centered_on_buf(buf, font_mid, bx1 + 5, by1 + 5, bx2 - 5, by2 - 5, _(labels[b]));
	}
}


//--------- In-Game Options Menu (OPTIONS) ---------//

void localize_options_menu(VgaBuf *buf)
{
	static const char * const check[] = {
		"Sound Effects Volume", "Music Volume", "Play Music", "Help",
		"Display News", "Game Speed", "Scrolling Speed"
	};
	if( !any_translated(check, 7) )
		return;

	const int sx = 100, sy = 100, sw = 32, sh = 20;

	// Section labels
	patch_label(buf, font_mid,  68, 120, 248, 148, sx, sy, sw, sh, N_("Sound Effects Volume"));
	patch_label(buf, font_mid, 434, 120, 558, 148, sx, sy, sw, sh, N_("Music Volume"));
	patch_label(buf, font_mid,  68, 164, 174, 194, sx, sy, sw, sh, N_("Play Music"));
	patch_label(buf, font_mid,  68, 248, 114, 276, sx, sy, sw, sh, N_("Help"));
	patch_label(buf, font_mid,  68, 322, 192, 352, sx, sy, sw, sh, N_("Display News"));
	patch_label(buf, font_mid,  68, 406, 188, 434, sx, sy, sw, sh, N_("Game Speed"));
	patch_label(buf, font_mid,  68, 452, 192, 480, sx, sy, sw, sh, N_("Scrolling Speed"));
	patch_label(buf, font_mid, 394, 248, 566, 276, sx, sy, sw, sh, N_("Reports Background"));
	patch_label(buf, font_mid, 394, 322, 566, 352, sx, sy, sw, sh, N_("Show Unit Identities"));
	patch_label(buf, font_mid, 394, 424, 566, 452, sx, sy, sw, sh, N_("Show Unit Paths"));

	// Slider legends
	tile_buf_rect(buf, 264, 104, 420, 120, sx, sy, sw, sh);
	draw_text_on_buf(buf, font_small, 266, 105, _("Silent"));
	draw_centered_on_buf(buf, font_small, 264, 104, 360, 120, _("Low"));
	draw_right_on_buf(buf, font_small, 418, 105, _("High"));

	tile_buf_rect(buf, 566, 104, 722, 120, sx, sy, sw, sh);
	draw_text_on_buf(buf, font_small, 568, 105, _("Silent"));
	draw_centered_on_buf(buf, font_small, 566, 104, 662, 120, _("Low"));
	draw_right_on_buf(buf, font_small, 720, 105, _("High"));

	tile_buf_rect(buf, 196, 391, 352, 407, sx, sy, sw, sh);
	draw_text_on_buf(buf, font_small, 196, 392, _("Paused"));
	draw_centered_on_buf(buf, font_small, 200, 391, 290, 407, _("Low"));
	draw_right_on_buf(buf, font_small, 350, 392, _("High"));

	tile_buf_rect(buf, 196, 434, 352, 450, sx, sy, sw, sh);
	draw_text_on_buf(buf, font_small, 198, 435, _("Low"));
	draw_right_on_buf(buf, font_small, 350, 435, _("High"));

	// Option buttons (BASIC_OPTION_X_SPACE=78, BASIC_OPTION_HEIGHT=32)
	static const char * const races[7] = {
		N_("Chinese"), N_("Greek"), N_("Japanese"), N_("Maya"),
		N_("Persian"), N_("Norman"), N_("Viking")
	};
	for( int i = 0; i < 7; i++ )
		patch_stone_button(buf, font_san, 181 + i * 78, 162, 181 + (i + 1) * 78 - 1, 162 + 31, sx, sy, sw, sh, races[i]);

	static const char * const helps[3] = { N_("None"), N_("Brief"), N_("Detailed") };
	for( int i = 0; i < 3; i++ )
		patch_stone_button(buf, font_san, 120 + i * 78, 244, 120 + (i + 1) * 78 - 1, 244 + 31, sx, sy, sw, sh, helps[i]);

	static const char * const news[2] = { N_("All"), N_("Major") };
	for( int i = 0; i < 2; i++ )
		patch_stone_button(buf, font_san, 198 + i * 78, 320, 198 + (i + 1) * 78 - 1, 320 + 31, sx, sy, sw, sh, news[i]);

	static const char * const reports[2] = { N_("Opaque"), N_("Transparent") };
	for( int i = 0; i < 2; i++ )
		patch_stone_button(buf, font_san, 572 + i * 78, 244, 572 + (i + 1) * 78 - 1, 244 + 31, sx, sy, sw, sh, reports[i]);

	static const char * const icons[2] = { N_("Always"), N_("Under Cursor") };
	for( int i = 0; i < 2; i++ )
		patch_stone_button(buf, font_san, 572 + i * 78, 320, 572 + (i + 1) * 78 - 1, 320 + 31, sx, sy, sw, sh, icons[i]);

	static const char * const paths[4] = { N_("No"), N_("Main Map"), N_("World Map"), N_("Both") };
	for( int i = 0; i < 4; i++ )
	{
		int x = 572 + (i / 2) * 78;
		int y = 408 + (i % 2) * 32;
		patch_stone_button(buf, font_san, x, y, x + 77, y + 31, sx, sy, sw, sh, paths[i]);
	}
}


//--------- Single Player Setup Menu (SPG-BSC / O1 / O2 / GOAL) ---------//

void localize_spg_page(VgaBuf *buf, int optionMode)
{
	static const char * const check[] = {
		"Basic Options", "Advanced Options I", "Advanced Options II", "Goals", "New Single Player Game"
	};
	if( !any_translated(check, 5) )
		return;

	const int sx = 110, sy = 192, sw = 48, sh = 24; // clean bright inner marble patch
	const int offsetY = 124;

	// Title banner at top (234, 15, 327x24) over outer stone texture
	tile_buf_rect(buf, 230, 14, 566, 42, 120, 14, 48, 28);
	draw_centered_on_buf(buf, font_bible, 230, 14, 566, 42, _("New Single Player Game"));

	// 4 Tabs & right Difficulty header (shared by all 4 pages)
	patch_label(buf, font_mid,  96, 134, 218, 176, sx, sy, sw, sh, N_("Basic Options"),       Font::CENTER_JUSTIFY);
	patch_label(buf, font_mid, 232, 134, 360, 176, sx, sy, sw, sh, N_("Advanced Options I"),  Font::CENTER_JUSTIFY);
	patch_label(buf, font_mid, 374, 134, 502, 176, sx, sy, sw, sh, N_("Advanced Options II"), Font::CENTER_JUSTIFY);
	patch_label(buf, font_mid, 516, 134, 646, 176, sx, sy, sw, sh, N_("Goals"),               Font::CENTER_JUSTIFY);
	patch_label(buf, font_san, 714, 182, 780, 206, sx, sy, sw, sh, N_("Difficulty"),          Font::CENTER_JUSTIFY);

	if( optionMode == 0 ) // OPTION_BASIC (SPG-BSC, MAX_RACE == 10)
	{
		patch_label(buf, font_san, 104, 224, 216, 252, sx, sy, sw, sh, N_("Your Nationality"), Font::RIGHT_JUSTIFY);
		patch_label(buf, font_san, 104, 288, 190, 314, sx, sy, sw, sh, N_("Your Color"),       Font::RIGHT_JUSTIFY);

		tile_buf_rect(buf, 466, 276, 558, 330, sx, sy, sw, sh);
		draw_para_on_buf(buf, font_san, 466, 282, 558, 330, _("Computer Controlled Kingdoms"), 2, Font::CENTER_JUSTIFY);

		patch_label(buf, font_san, 104, 340, 198, 364, sx, sy, sw, sh, N_("Difficulty"), Font::RIGHT_JUSTIFY);
		patch_label(buf, font_san, 168, 374, 401, 394, sx, sy, sw, sh, N_("Terrain"),    Font::CENTER_JUSTIFY);
		patch_label(buf, font_san, 439, 374, 672, 394, sx, sy, sw, sh, N_("Land Mass"),  Font::CENTER_JUSTIFY);
		patch_label(buf, font_san, 205, 446, 314, 470, sx, sy, sw, sh, N_("Your Name"),  Font::RIGHT_JUSTIFY);

		static const char * const races10[10] = {
			N_("Chinese"), N_("Egyptian"), N_("Greek"), N_("Japanese"), N_("Maya"),
			N_("Mughul"),  N_("Norman"),   N_("Persian"), N_("Viking"), N_("Zulu")
		};
		for( int i = 0; i < 10; i++ )
		{
			int x = 222 + (i % 5) * 78;
			int y = offsetY + 81 + (i / 5) * 32;
			patch_stone_button(buf, font_san, x, y, x + 77, y + 31, sx, sy, sw, sh, races10[i]);
		}

		static const char * const diffs[6] = {
			N_("Level I"), N_("Level II"), N_("Level III"), N_("Level IV"), N_("Level V"), N_("Custom")
		};
		for( int i = 0; i < 6; i++ )
		{
			int x = 205 + i * 78;
			int y = offsetY + 194 + 17;
			patch_stone_button(buf, font_san, x, y, x + 77, y + 31, sx, sy, sw, sh, diffs[i]);
		}

		static const char * const terrains[3] = { N_("Standard"), N_("Snow"), N_("Badlands") };
		for( int i = 0; i < 3; i++ )
		{
			int x = 168 + i * 78;
			int y = offsetY + 258 + 17;
			patch_stone_button(buf, font_san, x, y, x + 77, y + 31, sx, sy, sw, sh, terrains[i]);
		}

		static const char * const lands[3] = { N_("Small"), N_("Medium"), N_("Large") };
		for( int i = 0; i < 3; i++ )
		{
			int x = 439 + i * 78;
			int y = offsetY + 258 + 17;
			patch_stone_button(buf, font_san, x, y, x + 77, y + 31, sx, sy, sw, sh, lands[i]);
		}
	}
	else if( optionMode == 1 ) // OPTION_ADVANCED (SPG-O1)
	{
		patch_label(buf, font_san, 152, 232, 328, 256, sx, sy, sw, sh, N_("World Map"));
		patch_label(buf, font_san, 496, 232, 560, 256, sx, sy, sw, sh, N_("Map I.D."));
		patch_label(buf, font_san, 152, 264, 328, 288, sx, sy, sw, sh, N_("Fog of War"));
		patch_label(buf, font_san, 152, 296, 328, 320, sx, sy, sw, sh, N_("Human's Treasure"));
		patch_label(buf, font_san, 152, 328, 328, 352, sx, sy, sw, sh, N_("Computer's Treasure"));
		patch_label(buf, font_san, 152, 360, 328, 384, sx, sy, sw, sh, N_("Computer's Aggressiveness"));
		patch_label(buf, font_san, 152, 392, 328, 416, sx, sy, sw, sh, N_("Fryhtans"));
		patch_label(buf, font_san, 152, 424, 328, 448, sx, sy, sw, sh, N_("Random Kingdoms"));

		static const char * const expBtns[2] = { N_("Explored"), N_("Unexplored") };
		for( int i = 0; i < 2; i++ )
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 103, 335 + (i + 1) * 78 - 1, offsetY + 103 + 31, sx, sy, sw, sh, expBtns[i]);

		static const char * const onOff[2] = { N_("On"), N_("Off") };
		for( int i = 0; i < 2; i++ )
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 135, 335 + (i + 1) * 78 - 1, offsetY + 135 + 31, sx, sy, sw, sh, onOff[i]);

		static const char * const treas[4] = { N_("Small"), N_("Medium"), N_("Large"), N_("Very Large") };
		for( int i = 0; i < 4; i++ )
		{
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 167, 335 + (i + 1) * 78 - 1, offsetY + 167 + 31, sx, sy, sw, sh, treas[i]);
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 199, 335 + (i + 1) * 78 - 1, offsetY + 199 + 31, sx, sy, sw, sh, treas[i]);
		}

		static const char * const aggr[4] = { N_("Low"), N_("Medium"), N_("High"), N_("Very High") };
		for( int i = 0; i < 4; i++ )
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 231, 335 + (i + 1) * 78 - 1, offsetY + 231 + 31, sx, sy, sw, sh, aggr[i]);

		static const char * const fryh[3] = { N_("None"), N_("Defensive"), N_("Offensive") };
		for( int i = 0; i < 3; i++ )
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 263, 335 + (i + 1) * 78 - 1, offsetY + 263 + 31, sx, sy, sw, sh, fryh[i]);

		static const char * const yesNo[2] = { N_("Yes"), N_("No") };
		for( int i = 0; i < 2; i++ )
			patch_stone_button(buf, font_san, 335 + i * 78, offsetY + 295, 335 + (i + 1) * 78 - 1, offsetY + 295 + 31, sx, sy, sw, sh, yesNo[i]);
	}
	else if( optionMode == 2 ) // OPTION_ADVANCE2 (SPG-O2)
	{
		patch_label(buf, font_san, 136, 228, 328, 252, sx, sy, sw, sh, N_("Natural Resources at Start"));
		patch_label(buf, font_san, 136, 260, 328, 284, sx, sy, sw, sh, N_("Natural Resources Nearby?"));
		patch_label(buf, font_san, 136, 292, 328, 316, sx, sy, sw, sh, N_("Independent Villages"));
		patch_label(buf, font_san, 136, 324, 328, 348, sx, sy, sw, sh, N_("Independent Village Resistance"));
		patch_label(buf, font_san, 136, 356, 328, 380, sx, sy, sw, sh, N_("New Villages Emerge?"));
		patch_label(buf, font_san, 136, 388, 328, 412, sx, sy, sw, sh, N_("New Kingdoms Emerge?"));
		patch_label(buf, font_san, 136, 420, 328, 444, sx, sy, sw, sh, N_("Random Events"));

		static const char * const yesNo[2] = { N_("Yes"), N_("No") };
		for( int i = 0; i < 2; i++ )
		{
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 132, 332 + (i + 1) * 78 - 1, offsetY + 132 + 31, sx, sy, sw, sh, yesNo[i]);
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 228, 332 + (i + 1) * 78 - 1, offsetY + 228 + 31, sx, sy, sw, sh, yesNo[i]);
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 260, 332 + (i + 1) * 78 - 1, offsetY + 260 + 31, sx, sy, sw, sh, yesNo[i]);
		}

		static const char * const fewMany[3] = { N_("Few"), N_("More"), N_("Many") };
		for( int i = 0; i < 3; i++ )
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 164, 332 + (i + 1) * 78 - 1, offsetY + 164 + 31, sx, sy, sw, sh, fewMany[i]);

		static const char * const lowHigh[3] = { N_("Low"), N_("Medium"), N_("High") };
		for( int i = 0; i < 3; i++ )
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 196, 332 + (i + 1) * 78 - 1, offsetY + 196 + 31, sx, sy, sw, sh, lowHigh[i]);

		static const char * const events[4] = { N_("Never"), N_("Seldom"), N_("Occasional"), N_("Frequent") };
		for( int i = 0; i < 4; i++ )
			patch_stone_button(buf, font_san, 332 + i * 78, offsetY + 292, 332 + (i + 1) * 78 - 1, offsetY + 292 + 31, sx, sy, sw, sh, events[i]);
	}
	else if( optionMode == 3 ) // OPTION_GOAL (SPG-GOAL)
	{
		patch_label(buf, font_mid, 210, 228, 560, 258, sx, sy, sw, sh, N_("A Kingdom will achieve Victory when:"));
		patch_label(buf, font_san, 242, 268, 520, 294, sx, sy, sw, sh, N_("It Defeats all other Kingdoms"));

		tile_buf_rect(buf, 242, 296, 620, 334, sx, sy, sw, sh);
		draw_para_on_buf(buf, font_san, 242, 300, 620, 334,
			_("All Fryhtans have been Destroyed and it achieves the highest Fryhtan Battling Score"),
			2, Font::LEFT_JUSTIFY);

		patch_label(buf, font_san, 242, 334, 446, 360, sx, sy, sw, sh, N_("It achieves a Population of"));
		patch_label(buf, font_san, 242, 366, 446, 392, sx, sy, sw, sh, N_("It reaches an Economic Score of"));
		patch_label(buf, font_san, 242, 398, 446, 424, sx, sy, sw, sh, N_("It reaches a Total Score of"));
		patch_label(buf, font_san, 242, 430, 446, 456, sx, sy, sw, sh, N_("The Goal must be achieved within"));
		patch_label(buf, font_san, 488, 432, 524, 454, sx, sy, sw, sh, N_("Years"), Font::CENTER_JUSTIFY);
	}
}


//--------- Common Bitmap Text Buttons (Button3D) ---------//

void localize_button3d(VgaBuf *buf, int x1, int y1, int x2, int y2, const char *buttonName, int pushedFlag)
{
	if( !buf || !buttonName || !buttonName[0] )
		return;

	struct BtnMap { const char *name; const char *msgid; int insetX; int insetY; int bigFont; };
	static const BtnMap map[] = {
		{ "START-U",  N_("Start"),    14, 11, 1 },
		{ "CANCEL-U", N_("Cancel"),   14, 11, 1 },
		{ "RETURN-U", N_("Return"),   14, 11, 1 },
		{ "CREATE-U", N_("Create"),   14, 11, 1 },
		{ "JOIN-U",   N_("Join"),     14, 11, 1 },
		{ "READY-U",  N_("Ready"),    14, 11, 1 },
		{ "MENU-U",   N_("Menu"),      7,  7, 0 },
		{ "LOAD",     N_("Load"),      5,  4, 0 },
		{ "SAVE",     N_("Save"),      5,  4, 0 },
		{ "SAVE-NEW", N_("Save New"),  5,  4, 0 },
		{ "DELETE",   N_("Delete"),    5,  4, 0 },
		{ "CANCEL1",  N_("Cancel"),    5,  4, 0 },
	};

	const BtnMap *found = NULL;
	for( size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++ )
	{
		if( strcmp(buttonName, map[i].name) == 0 )
		{
			found = &map[i];
			break;
		}
	}
	if( !found || !has_translation(found->msgid) )
		return;

	int ix1 = x1 + found->insetX;
	int iy1 = y1 + found->insetY;
	int ix2 = x2 - found->insetX;
	int iy2 = y2 - found->insetY;
	if( ix2 <= ix1 + 8 || iy2 <= iy1 + 4 )
		return;

	// Sample a clean stone strip along the inner edge of the button itself
	// Big 166x46 buttons have clean stone at left x=[ix1..ix1+11]; MENU-U has clean stone at top y=[iy1..iy1+5];
	// 99x26 buttons (LOAD/SAVE/DELETE/CANCEL1) have clean stone at left x=[ix1..ix1+9].
	if( strcmp(found->name, "MENU-U") == 0 )
		tile_buf_rect(buf, ix1, iy1, ix2, iy2, ix1, iy1, ix2 - ix1 + 1, 6);
	else if( found->bigFont )
		tile_buf_rect(buf, ix1, iy1, ix2, iy2, ix2 - 9, iy1, 10, iy2 - iy1 + 1);
	else
		tile_buf_rect(buf, ix1, iy1, ix2, iy2, ix1, iy1, 10, iy2 - iy1 + 1);

	int shift = pushedFlag ? 1 : 0;
	Font &font = found->bigFont ? font_bible : font_mid;
	draw_centered_on_buf(buf, font, ix1 + shift, iy1 + shift, ix2 + shift, iy2 + shift, _(found->msgid));
}
