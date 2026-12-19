/*
 * Seven Kingdoms: Ancient Adversaries
 *
 * Copyright 1997,1998 Enlight Software Ltd.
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
 *
 */

//Filename    : OFONT.CPP
//Description : Font Object

#include <string.h>
#include <ALL.h>
#include <IMGFUN.h>
#include <OVGA.h>
#include <vga_util.h>
#include <OSTR.h>
#include <OINFO.h>
#include <OGAME.h>
#include <OMOUSE.h>
#include <ONATION.h>
#include <OHELP.h>
#include <LocaleRes.h>
#include <OFONT.h>

//--------------------------------------------------------//
// A font resource file is composed of three parts :
//
// one FontHeader;
// one FontInfo for each character;
// Bitmap data.
//--------------------------------------------------------//

//-------- Define struct FontHeader -------//

#pragma pack(1)
struct FontHeader
{
	unsigned	short	max_width;
	unsigned short max_height;
   unsigned short std_height;
	unsigned short first_char;		// ascii code of the first character
	unsigned	short last_char;		// ascii code of the last character
};
#pragma pack()

//-------- Define struct FontInfo -------//

#pragma pack(1)
struct FontInfo	// info for each character
{
	char				offset_y;
	unsigned char	width;
	unsigned char	height;
	uint32_t			bitmap_offset;	// file offset relative to bitmap data
};
#pragma pack()

//--------------------------------------------------------//
// A Unicode font resource file can have glyphs for any
// Unicode characters, such as Chinese characters. It is
// composed of four parts :
//
// one UnicodeFontHeader;
// one uint32_t code point for each character, ascending;
// one FontInfo for each character, in the same order;
// Bitmap data.
//
// It starts with UNICODE_FONT_MAGIC. A FontHeader cannot
// start with these bytes, as they would make a max_width
// of over 18000 pixels.
//--------------------------------------------------------//

#define UNICODE_FONT_MAGIC   "UFNT"
#define UNICODE_FONT_VERSION 1

//-------- Define struct UnicodeFontHeader -------//

#pragma pack(1)
struct UnicodeFontHeader
{
	char     magic[4];         // UNICODE_FONT_MAGIC
	uint16_t version;          // UNICODE_FONT_VERSION
	uint16_t max_width;
	uint16_t max_height;
	uint16_t std_height;
	uint32_t glyph_count;      // no. of characters in the font
};
#pragma pack()

//--------- Define macro constant ------------//

#define HYPER_FIELD_COLOR 	V_LIGHT_BLUE
#define ASCII_ZERO 0x30

//--------- Define line break classes ---------//
//
// Chinese and Japanese text has no spaces between words.
// A line can break before or after an ideographic
// character, but not before closing punctuation or after
// opening punctuation. This is a simplified form of the
// Unicode line breaking algorithm (UAX #14).
//
enum
{
	LINE_BREAK_OTHER = 0,     // e.g. Latin letters: break at spaces only
	LINE_BREAK_IDEOGRAPHIC,   // e.g. Chinese characters
	LINE_BREAK_OPEN,          // opening punctuation: no break after
	LINE_BREAK_CLOSE,         // closing punctuation: no break before
	LINE_BREAK_CLOSE_WIDE,    // CJK closing punctuation: no break before, break after
};

//--------- German character table -------//

//#ifdef GERMAN
//#define GERMAN_CHAR_COUNT  	7

//	their DOS ascii characters:			 ü    ä    ß    ö    Ä    Ü    Ö
//static short german_ascii_array[]  = { 252, 228, 223, 246, 196, 220, 214 };
//static short german_bmp_id_array[] = { 121, 100,  95, 116, 128, 151, 145 };
//#endif

//------- Define static member variable --------//

short      Font::hyper_field_count;
HyperField Font::hyper_field_array[MAX_HYPER_FIELD];

static int text_line_count;     // used by text_width() & text_height() only


//--------- Begin of static function read_char ---------//
//
// Read one character of text.
//
// <const char*> textPtr  = the character to read
// <int>         maxLen   = the no. of bytes that can be read (at least 1),
//                          the character also ends at a NUL byte
// <char>        utf8Flag = whether the text is UTF-8
// <uint32_t*>   textChar = for returning the character: the byte itself,
//                          or its Unicode code point if utf8Flag is set
//
// In UTF-8 text, a byte that does not begin a valid and complete UTF-8
// sequence is read as one ISO-8859-1 character, so that such text, like
// the text typed in an input field, is still displayed.
//
// Return : <int> the no. of bytes read
//
static int read_char(const char* textPtr, int maxLen, char utf8Flag, uint32_t* textChar)
{
	const unsigned char* p = (const unsigned char*) textPtr;
	uint32_t code = p[0];
	uint32_t minCode;
	int      charLen;

	*textChar = code;

	if( !utf8Flag || code < 0x80 )
		return 1;

	if( code >= 0xC2 && code <= 0xDF )
	{
		charLen = 2;
		code   &= 0x1F;
		minCode = 0x80;
	}
	else if( code >= 0xE0 && code <= 0xEF )
	{
		charLen = 3;
		code   &= 0x0F;
		minCode = 0x800;
	}
	else if( code >= 0xF0 && code <= 0xF4 )
	{
		charLen = 4;
		code   &= 0x07;
		minCode = 0x10000;
	}
	else
		return 1;

	if( charLen > maxLen )
		return 1;

	for( int i=1 ; i<charLen ; i++ )
	{
		if( (p[i] & 0xC0) != 0x80 )      // also stops at a NUL byte
			return 1;

		code = (code << 6) | (p[i] & 0x3F);
	}

	if( code < minCode || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF) )
		return 1;      // overlong form, beyond Unicode, or a surrogate

	*textChar = code;
	return charLen;
}
//----------- End of static function read_char ---------//


//--------- Begin of static function line_break_class ---------//
//
// <uint32_t> textChar = the Unicode code point of the character
//
// Return : <int> the LINE_BREAK_* class of the character
//
static int line_break_class(uint32_t textChar)
{
	switch( textChar )
	{
		case '(': case '[': case '{':
		case 0x2018: case 0x201C:      // left quotation marks
		case 0x3008: case 0x300A: case 0x300C: case 0x300E: case 0x3010:   // CJK left brackets
		case 0x3014: case 0x3016: case 0x3018: case 0x301A: case 0x301D:
		case 0xFF08: case 0xFF3B: case 0xFF5B: case 0xFF5F: case 0xFF62:   // fullwidth left brackets
			return LINE_BREAK_OPEN;

		case ')': case ']': case '}': case ',': case '.':
		case ':': case ';': case '!': case '?': case '%':
		case 0x2019: case 0x201D:      // right quotation marks
		case 0x2025: case 0x2026: case 0x2027:     // two and three dot leaders, hyphenation point
			return LINE_BREAK_CLOSE;

		case 0x3001: case 0x3002: case 0x3005:     // ideographic comma, full stop, iteration mark
		case 0x3009: case 0x300B: case 0x300D: case 0x300F: case 0x3011:   // CJK right brackets
		case 0x3015: case 0x3017: case 0x3019: case 0x301B: case 0x301E: case 0x301F:
		case 0x303B:
		case 0x3041: case 0x3043: case 0x3045: case 0x3047: case 0x3049:   // small hiragana
		case 0x3063: case 0x3083: case 0x3085: case 0x3087: case 0x308E: case 0x3095: case 0x3096:
		case 0x309B: case 0x309C: case 0x309D: case 0x309E:                // sound marks, iteration marks
		case 0x30A1: case 0x30A3: case 0x30A5: case 0x30A7: case 0x30A9:   // small katakana
		case 0x30C3: case 0x30E3: case 0x30E5: case 0x30E7: case 0x30EE: case 0x30F5: case 0x30F6:
		case 0x30FB: case 0x30FC: case 0x30FD: case 0x30FE:                // middle dot, prolonged sound mark
		case 0xFF01: case 0xFF05: case 0xFF09: case 0xFF0C: case 0xFF0E:   // fullwidth ! % ) , .
		case 0xFF1A: case 0xFF1B: case 0xFF1F: case 0xFF3D: case 0xFF5D:   // fullwidth : ; ? ] }
		case 0xFF60: case 0xFF61: case 0xFF63: case 0xFF64: case 0xFF65:   // halfwidth CJK punctuation
		case 0xFF70: case 0xFF9E: case 0xFF9F:
			return LINE_BREAK_CLOSE_WIDE;
	}

	if( (textChar >= 0x31F0 && textChar <= 0x31FF) ||     // small katakana extension
		 (textChar >= 0xFF67 && textChar <= 0xFF6F) )       // halfwidth small katakana
	{
		return LINE_BREAK_CLOSE_WIDE;
	}

	if( (textChar >= 0x2E80 && textChar <= 0x2FFF) ||     // CJK and Kangxi radicals
		 (textChar >= 0x3000 && textChar <= 0x4DBF) ||     // CJK symbols, kana, bopomofo, CJK extension A
		 (textChar >= 0x4E00 && textChar <= 0x9FFF) ||     // CJK unified ideographs
		 (textChar >= 0xF900 && textChar <= 0xFAFF) ||     // CJK compatibility ideographs
		 (textChar >= 0xFF00 && textChar <= 0xFFEF) ||     // fullwidth and halfwidth forms
		 (textChar >= 0x20000 && textChar <= 0x3FFFD) )    // CJK extension B and later
	{
		return LINE_BREAK_IDEOGRAPHIC;
	}

	return LINE_BREAK_OTHER;
}
//----------- End of static function line_break_class ---------//


//--------- Begin of static function can_break_between ---------//
//
// <int> classBefore, classAfter = the line break classes of two
//                                 characters next to each other
//
// Return : <int> 1 - a line can break between them; 0 - it cannot
//
static int can_break_between(int classBefore, int classAfter)
{
	if( classAfter == LINE_BREAK_CLOSE || classAfter == LINE_BREAK_CLOSE_WIDE ||
		 classBefore == LINE_BREAK_OPEN )
	{
		return 0;
	}

	return classBefore == LINE_BREAK_IDEOGRAPHIC || classAfter == LINE_BREAK_IDEOGRAPHIC ||
		classBefore == LINE_BREAK_CLOSE_WIDE;
}
//----------- End of static function can_break_between ---------//

//----------- Begin of function Font Constructor -------//

Font::Font(char* fontName)
{
	init_flag = 0;
	next_text_ptr = NULL;
	next_text_y = 0;
	line_count = 0;
	font_height = 0;
	std_font_height = 0;
	max_font_height = 0;
	max_font_width = 0;
	space_width = 0;
	inter_char_space = 0;
	first_char = 0;
	last_char = 0;
	font_info_array = NULL;
	font_bitmap_buf = NULL;
	ext_glyph_count = 0;
	ext_code_array = NULL;
	ext_info_array = NULL;
	utf8_flag = 0;

	if( fontName )
		init(fontName);
}
//------------- End of function Font Constructor -------//


//--------- Begin of function Font::get_glyph ---------//
//
// <uint32_t> textChar = the character: a byte of the text, or a
//                       Unicode code point if utf8_flag is set
//
// Return : <FontInfo*> the info of the character's glyph,
//                      NULL if the font has no glyph for it
//
inline FontInfo* Font::get_glyph(uint32_t textChar)
{
	if( textChar >= first_char && textChar <= last_char )
		return font_info_array + (textChar - first_char);

	if( ext_glyph_count > 0 && textChar > last_char )
	{
		int low = 0, high = ext_glyph_count-1;

		while( low <= high )
		{
			int mid = (low+high)/2;

			if( ext_code_array[mid] < textChar )
				low = mid+1;
			else if( ext_code_array[mid] > textChar )
				high = mid-1;
			else
				return ext_info_array + mid;
		}
	}

	return NULL;
}
//----------- End of function Font::get_glyph ---------//


//----------- Begin of function Font Destructor -------//

Font::~Font()
{
	deinit();
}
//------------- End of function Font Destructor -------//


//-------- Begin of function Font::init -----------//
//
// <char*> fontName     = name of the font type.
//                        (e.g. "STD" will load "FNT_STD.RES" )
//
// [int] interCharSpace = inter-character space
//                        (default:1)
//
// [int] italicShift    = horzontal back shifting for italic font
//                        (default:0)
//
// Return : 1 - succeed;
//          0 - reading palette file error
//
void Font::init(const char* fontName, int interCharSpace, int italicShift)
{
	if( init_flag )
		deinit();

	inter_char_space = interCharSpace;

	//---------- open the font file -----------//

	File fontFile;

	String str;

	str  = DIR_RES;
	str += "FNT_";
	str += fontName;
	str += ".RES";

	fontFile.file_open(str);

	//-------- read in the font header ---------//

	FontHeader fontHeader;

	fontFile.file_read( &fontHeader, sizeof(FontHeader) );

	int glyphCount;
	int headerSize;

	if( !memcmp(&fontHeader, UNICODE_FONT_MAGIC, 4) )
	{
		//------ Unicode font: read in the code point list ------//

		UnicodeFontHeader unicodeHeader;

		fontFile.file_seek(0);
		fontFile.file_read( &unicodeHeader, sizeof(UnicodeFontHeader) );

		if( unicodeHeader.version != UNICODE_FONT_VERSION || unicodeHeader.glyph_count < 1 )
			err.run( "Unsupported font file %s", (char*) str );

		max_font_width  = unicodeHeader.max_width;
		max_font_height = unicodeHeader.max_height;
		std_font_height = unicodeHeader.std_height;

		glyphCount = unicodeHeader.glyph_count;

		uint32_t* codeArray = (uint32_t*) mem_add( sizeof(uint32_t) * glyphCount );

		fontFile.file_read( codeArray, sizeof(uint32_t) * glyphCount );

		for( int i=1 ; i<glyphCount ; i++ )
		{
			if( codeArray[i] <= codeArray[i-1] )
				err.run( "Unsorted font file %s", (char*) str );
		}

		//--- the first run of consecutive code points is indexed directly, the rest are searched ---//

		int directCount = 0;

		if( codeArray[0] <= 0xFFFF )
		{
			directCount = 1;

			while( directCount < glyphCount && codeArray[directCount] <= 0xFFFF &&
				codeArray[directCount] == codeArray[0]+directCount )
			{
				directCount++;
			}

			first_char = codeArray[0];
			last_char  = codeArray[directCount-1];
		}
		else
		{
			first_char = 1;		// no directly indexed characters
			last_char  = 0;
		}

		ext_glyph_count = glyphCount - directCount;

		if( ext_glyph_count > 0 )
		{
			ext_code_array = (uint32_t*) mem_add( sizeof(uint32_t) * ext_glyph_count );
			memcpy( ext_code_array, codeArray+directCount, sizeof(uint32_t) * ext_glyph_count );
		}

		mem_del( codeArray );

		headerSize = sizeof(UnicodeFontHeader) + sizeof(uint32_t) * glyphCount;
	}
	else
	{
		max_font_width  = fontHeader.max_width;
		max_font_height = fontHeader.max_height;
		std_font_height = fontHeader.std_height;

		first_char  	 = fontHeader.first_char;
		last_char		 = fontHeader.last_char;

		glyphCount = last_char-first_char+1;
		headerSize = sizeof(FontHeader);
	}

	font_height		 = std_font_height;		// its default is std_font_height, but can be set to max_font_height

	//----------- read in font info ------------//

	int infoArraySize = sizeof(FontInfo) * glyphCount;

	font_info_array = (FontInfo*) mem_add( infoArraySize );

	fontFile.file_read( font_info_array, infoArraySize );

	if( ext_glyph_count > 0 )
		ext_info_array = font_info_array + (glyphCount - ext_glyph_count);

	//------- process italic shift --------//

	if( italicShift )
	{
		for( int i=0 ; i<glyphCount ; i++ )
			font_info_array[i].width -= italicShift;
	}

	//---------- read in bitmap data ----------//

	int bitmapBufSize = fontFile.file_size() - headerSize - infoArraySize;

	font_bitmap_buf = mem_add( bitmapBufSize);

	fontFile.file_read( font_bitmap_buf, bitmapBufSize );

	//---- get the width of the space character ----//
	//
	// since in some font, the space char is too narrow,
	// we use the width of 't' as space instead
	//
	//----------------------------------------------//

	FontInfo* spaceInfo = get_glyph('t');

	space_width = spaceInfo ? spaceInfo->width : max_font_width/2;

	//----------------------------------------------//

	fontFile.file_close();

#ifdef ENABLE_NLS
	cd = locale_res.cd;
	utf8_flag = locale_res.utf8_flag;
#endif

	init_flag = 1;
}
//---------- End of function Font::init ----------//


//----------- Start of function Font::deinit ---------//
//
void Font::deinit()
{
	if( font_info_array )
	{
		mem_del( font_info_array );
		font_info_array = NULL;
	}

	if( font_bitmap_buf )
	{
		mem_del( font_bitmap_buf );
		font_bitmap_buf = NULL;
	}

	if( ext_code_array )
	{
		mem_del( ext_code_array );
		ext_code_array = NULL;
	}

	ext_info_array = NULL;
	ext_glyph_count = 0;
	utf8_flag = 0;

	init_flag = 0;
}
//------------- End of function Font::deinit ---------//


//--------- Start of function Font::put ---------//
//
// write text with pre-inited fonts
//
// int x,y         = location of the font
// char* text      = the text to be put on screen
// [int] clearBack = clear background with back_color or not
//                   (default : 0)
// [int]  x2       = display font up to the right border x2 and also
//                   clear the area between the last character and right border
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::put(int x,int y,const char* textPtr, char clearBack, int x2 )
{
	err_when( x<0 || y<0 );

	if( !init_flag )
		return x;

#ifdef ENABLE_NLS
	textPtr = locale_res.conv_str(cd, textPtr);
#endif

	//-------- process translation ---------//

	uint32_t textChar;

	//-------------------------------------//

	int textPtrLen = strlen(textPtr);

	if( x2 < 0 ) // default
		x2 = x+max_font_width*textPtrLen;

	x2 = MIN( x2, VGA_WIDTH-1 );

	if( !Vga::use_back_buf )
		mouse.hide_area( x, y, x2, y+font_height );

	int y2 = y+max_font_height-1;

	//-------------------------------------//

	FontInfo* fontInfo;
	const char* textEnd = textPtr + textPtrLen;

	while( textPtr < textEnd )
	{
		int charLen = read_char(textPtr, textEnd - textPtr, utf8_flag, &textChar);

//#ifdef GERMAN
//		textChar = translate_german_char(textChar);
//#endif

		//--------------- space character ------------------//

		if( textChar == ' ' )
		{
			if( x+space_width > x2 )
				break;

			if( clearBack && !Vga::use_back_buf )	// copy texture from the back buffer as the background color
				vga_util.blt_buf( x, y, x+space_width-1, y+max_font_height-1, 0 );

			x += space_width;
		}

		//####### patch begin Gilbert 28/2 ########//
		// --------- control word: @COL# (nation color) -----------//

		else if( textChar == '@' && textEnd - textPtr >= 5 && !strncmp(textPtr, "@COL", 4) ) 	// display nation color bar in text
		{
			if( x2 >= 0 && x+NATION_COLOR_BAR_WIDTH-1 > x2 )      // exceed right border x2
				break;

			// get nation color and skip over the word
			textChar = (unsigned char)textPtr[4];
			charLen = 5;

			char colorCode = game.color_remap_array[textChar-ASCII_ZERO].main_color;

			nation_array.disp_nation_color(x, y+2, colorCode);

			x += NATION_COLOR_BAR_WIDTH;
		}

		//####### end begin Gilbert 28/2 ########//

		//------------- normal character ----------------//

		else if( (fontInfo = get_glyph(textChar)) != NULL )
		{
			if( x+fontInfo->width > x2 )
				break;

			if( fontInfo->width > 0 )
			{
				if( clearBack && !Vga::use_back_buf )
				{
					if( fontInfo->offset_y > 0 )			// clear the upper space areas of the character
						IMGcopy( vga_front.buf_ptr(), vga_front.buf_pitch(), vga_back.buf_ptr(), vga_back.buf_pitch(),
							x, y, x+fontInfo->width-1, y+fontInfo->offset_y-1 );

					IMGjoinTrans( vga_front.buf_ptr(), vga_front.buf_pitch(), 
						vga_back.buf_ptr(), vga_back.buf_pitch(), x,	y+fontInfo->offset_y, 
						font_bitmap_buf + fontInfo->bitmap_offset );

					int ty = y+fontInfo->offset_y+fontInfo->height-1;

					if( ty < y2 )			// clear the lower space areas of the character
						IMGcopy( vga_front.buf_ptr(), vga_front.buf_pitch(),
							vga_back.buf_ptr(), vga_back.buf_pitch(), x, ty+1, x+fontInfo->width-1, y2 );
				}
				else
				{
					IMGbltTrans( Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(), 
						x, y+fontInfo->offset_y, font_bitmap_buf + fontInfo->bitmap_offset );
				}

				x += fontInfo->width;		// inter-character space
			}
		}
		else
		{
			//------ tab or unknown character -------//

			if( textChar == '\t' )         // Tab
				x += space_width*8;          // one tab = 8 space chars
			else
				x += space_width;
		}

		//--------- inter-character space ---------//

		if( clearBack && !Vga::use_back_buf )	// copy texture from the back buffer as the background color
			vga_util.blt_buf( x, y, x+inter_char_space-1, y+max_font_height-1, 0 );
	
		x+=inter_char_space;
		textPtr += charLen;
	}

	//------ clear remaining area -------//

	if( clearBack && !Vga::use_back_buf )	// copy texture from the back buffer as the background color
		vga_util.blt_buf( x, y, x2, y+max_font_height-1, 0 );

	if( !Vga::use_back_buf )
		mouse.show_area();

	return x-1;
}
//----------- End of function Font::put ---------//


//#ifdef GERMAN
//--------- Start of function Font::translate_german_char ---------//
//
// <char> textChar  = the character to be translated
//
//short Font::translate_german_char(short textChar)
//{
//	for( int i=0 ; i<GERMAN_CHAR_COUNT ; i++ )
//	{
//		if( german_ascii_array[i] == textChar )
//			return first_char + german_bmp_id_array[i];
//	}
//	return textChar;
//}
//----------- End of function Font::translate_german_char ---------//
//#endif


//--------- Start of function Font::put_char ---------//
//
// <int>  x, y      = the position of the character
// <char> textChar  = the character
//
void Font::put_char(int x, int y, uint32_t textChar)
{
	FontInfo* fontInfo = get_glyph(textChar);

	if( fontInfo )
	{
		IMGbltTrans( Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
			x, y + fontInfo->offset_y, font_bitmap_buf + fontInfo->bitmap_offset );
	}
}
//----------- End of function Font::put_char ---------//


//--------- Start of function Font::right_put ---------//
//
// Display a string in right-justified format.
//
// <int>   x, y    = the right end position of displaying the string
// <char*> textPtr = the character
//
void Font::right_put(int x, int y, char* textPtr)
{
	int textWidth = text_width(textPtr);

	put( x-textWidth, y, textPtr );
}
//----------- End of function Font::right_put ---------//


//--------- Begin of function Font::text_width ----//
//
// Given the textPtr string, then calculate the width (unit:pixel).
//
// char* textPtr         = the textPtr to be put on screen
// [int] textPtrLen      = the length of the textPtr to be put
//                      (default : -1, until NULL character)
// [int] maxDispWidth = the maximum width can be displayed
//                      the textPtr width cannot > maxDispWidth
//
// Note : static var text_line_count is used to pass value to text_height()
//
// Return : <int> the screen width of the textPtr display using this font
//
int Font::text_width(const char* textPtr, int textPtrLen, int maxDispWidth)
{
	int       charWidth, x=0, maxLen=0, wordWidth=0;
	int       prevBreakClass = LINE_BREAK_OTHER;
	int       hasPrevChar = 0;
	uint32_t  textChar;
	uint32_t  lastChar = 0;
	FontInfo* fontInfo;

	if( !init_flag )
		return x;

#ifdef ENABLE_NLS
	textPtr = locale_res.conv_str(cd, textPtr);
#endif
	if( textPtrLen < 0 )
		textPtrLen = strlen(textPtr);
	if( textPtrLen < 1 )
		return 0;

	text_line_count=1;

	//-------------------------------------//

	const char* textEnd = textPtr + textPtrLen;

	while( *textPtr && textPtr < textEnd )
	{
		int charLen = read_char(textPtr, textEnd - textPtr, utf8_flag, &textChar);

//#ifdef GERMAN
//		textChar = translate_german_char(textChar);
//#endif

		//-- if the line exceed the given MAX width, advance to next line --//

		if( maxDispWidth && x > maxDispWidth )
		{
			maxLen = maxDispWidth;
			x      = wordWidth;    // the last word of the prev line wraps to next line
			text_line_count++;
		}

		//--- if the textPtr has more than 1 line, get the longest line ---//

		if( textChar == '\n' )
		{
			if( x>maxLen )
				maxLen=x;

			x=0;
			wordWidth=0;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
			text_line_count++;
			lastChar = textChar;
			textPtr += charLen;
			x += inter_char_space;
			continue;              // next character
		}

		// --------- control word: @COL# (nation color) -----------//

		else if( textChar == '@' && textEnd - textPtr >= 5 && !strncmp(textPtr, "@COL", 4) ) 	// display nation color bar in text
		{
			// skip over the word
			charLen = 5;

			x += NATION_COLOR_BAR_WIDTH;
			wordWidth = 0;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
		}

		//--- add the width of the character to the total line width ---//

		else if( textChar == ' ' )
		{
			x += space_width;
			wordWidth = 0;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
		}

		else
		{
			if( utf8_flag )
			{
				int curBreakClass = line_break_class(textChar);

				if( hasPrevChar && can_break_between(prevBreakClass, curBreakClass) )
					wordWidth = 0;

				prevBreakClass = curBreakClass;
				hasPrevChar = 1;
			}

			fontInfo = get_glyph(textChar);
			charWidth = fontInfo ? fontInfo->width : space_width;

			x         += charWidth;
			wordWidth += charWidth;
		}

		if( maxDispWidth && wordWidth > maxDispWidth )
		{
			x         -= wordWidth - maxDispWidth;
			wordWidth  = maxDispWidth;
		}

		lastChar = textChar;
		textPtr += charLen;
		x += inter_char_space;
	}

	//-------------------------------------------//

	if( maxDispWidth && x > maxDispWidth )
		text_line_count++;

	if( lastChar == '\n' )       // if last character is line feed, don't count double
		text_line_count--;

	return MAX(maxLen,x);
}
//----------- End of function Font::text_width ----//


//--------- Begin of function Font::text_height ----//
//
// text_width() must first be called, this function use the result
// from text_width() to calc the textPtr height.
//
// [int] lineSpace = space between lines
//                   ( default : DEFAULT_LINE_SPACE )
//
// Return : <int> the screen height of the textPtr display using this font
//
int Font::text_height(int lineSpace)
{
	return font_height * text_line_count +
			 lineSpace   * (text_line_count-1);
}
//----------- End of function Font::text_height ----//


//--------- Begin of function Font::next_line_break ----//
//
// Find the next place where a line of the text can break without a
// space, such as between two Chinese characters, using the same rules
// as put_paragraph(). This is for code that lays out its own lines.
//
// <const char*> textPtr = the text, ending with a NUL byte
//
// Return : <int> the no. of bytes before that place, or the length of
//                the text if a line cannot break inside it
//
int Font::next_line_break(const char* textPtr)
{
	const char* charPtr = textPtr;
	uint32_t    textChar;
	int         prevBreakClass = LINE_BREAK_OTHER;
	int         hasPrevChar = 0;

	while( *charPtr )
	{
		int charLen = read_char(charPtr, 4, utf8_flag, &textChar);
		int curBreakClass = line_break_class(textChar);

		if( hasPrevChar && can_break_between(prevBreakClass, curBreakClass) )
			break;

		prevBreakClass = curBreakClass;
		hasPrevChar = 1;
		charPtr += charLen;
	}

	return charPtr - textPtr;
}
//----------- End of function Font::next_line_break ----//


//--------- Begin of function Font::put_paragraph ------//
//
// Put a paragraph of textPtr on screen
// Given the area of the paragraph
// Automatical word wrap is available
//
// If the background color of the font is set, the area of the paragraph
// will be filled with the background color first.
//
// int x1,y1,x2,y2    = area of the textPtr
//
// char* textPtr         = the textPtr to be put on screen
//
// [int lineSpace]    = no. of pixel space between lines
//                      ( default : 2 )
//
// [int] startLine    = start display at which line
//                      ( default : 1, first line)
//
// [float wordPause]  = time pause between words
//                      ( default : 0 )
//
// [char dispFlag]    = display the textPtr or not, if called by count_line(),
//                      this would be 0.
//                      ( default : 1 )
//
// [char justify]     = how to justify the lines
//                      ( default : Font::AUTO_JUSTIFY )
//
//-------------------------------------------------------//
//
// It will store resulting paramteres :
//
// <char*> next_text_ptr = point to the textPtr just after this paragraph
//                         which has been put to the screen.
//
// <int>   next_text_y   = the endding y position of the paragraph and which
//                         is the y position which next paragraph can be put
//
// <int>   line_count    = the no. of lines has been displayed in current
//                         put_paragraph() session.
//
// <HyperField> hyper_field_array[] = an array of hyper-textPtred field
//
//-------------------------------------------------------//

void Font::put_paragraph(int x1, int y1, int x2, int y2, const char *textPtr,
								 int lineSpace, int startLine, char dispFlag, char justify)
{
	if( !init_flag || y1+font_height-1 > y2 )
		return;

#ifdef ENABLE_NLS
	textPtr = locale_res.conv_str(cd, textPtr);
#endif

	//--------- define vars ---------------//

	int      x,y,wordX;
	int      newWord;
	int      newLine;
	int      charWidth;
	int      prevBreakClass = LINE_BREAK_OTHER;
	int      hasPrevChar = 0;
	uint32_t textChar;
	const char *wordPtr;
	const char *linePtr;

	char  flag_under_line=0;     // attribute control flags
	char  flag_hyper_field=0;
	char  eot_flag=0;

	HyperField* hyper_field_ptr = hyper_field_array;
	FontInfo*   fontInfo;

	//--------- initialize vars ---------------//

	x       = x1;
	y       = y1;
	wordX   = 0;          // the width of the current word
	wordPtr = textPtr;
	linePtr = textPtr;
	newWord = 0;
	newLine = 0;
	charWidth = 0;

	line_count=0;

	hyper_field_count = 0;

	if( justify == AUTO_JUSTIFY )
		justify = LEFT_JUSTIFY; // FIXME: Should be based on locale

	//---------- prepare for display font ----------//

	if( dispFlag )
	{
		err_when( x1>x2 || y1>y2 || x1<0 || y1<0 || x2>=VGA_WIDTH || y2>=VGA_HEIGHT );

		if( !Vga::use_back_buf )     // if not say word by word, turn off mouse one time, otherwise turn off mouse one word at a time
			mouse.hide_area( x1,y1,x2,y2 );  // if the mouse cursor is in that area, hide it
	}

	//--------- loop for displaying textPtr ----------//

	while( !eot_flag )
	{
		const char *charPtr = textPtr;

		if( *textPtr ) // don't go past end
			textPtr += read_char(textPtr, 4, utf8_flag, &textChar);
		else
			textChar = 0;
//#ifdef GERMAN
//		textChar = translate_german_char(textChar);
//#endif

		//---------- control char: '_' -------------//

		if( textChar == '_' )       // e.g. _Title_, a line will be drawn under the word "Title"
		{
			// tracked in put_paragraph_line
			continue;
		}

		//-------- control char: '~' -----------//

		else if( textChar == '~' )       // e.g. ~Capital~, the word "Capital" is a hyper-textPtred field, pressing on it will link to the topic "Capital"
		{
			if( !flag_hyper_field )   // current '~' is the opening one
			{
				hyper_field_ptr->x1       = x;
				hyper_field_ptr->y1       = y;
				hyper_field_ptr->text_ptr = (textPtr+1);  // skip current '~'
			}
			else                      // current '~' is the closing one
			{
				hyper_field_ptr->x2       = x;
				hyper_field_ptr->y2       = y+font_height;
				hyper_field_ptr->text_len = textPtr - hyper_field_ptr->text_ptr;

				hyper_field_count++;
				hyper_field_ptr++;
				err_when( hyper_field_count >= MAX_HYPER_FIELD );
			}

			flag_hyper_field = !flag_hyper_field;
			continue;
		}

		// --------- control word: @COL# (nation color) -----------//

		else if( textChar == '@' && !strncmp(textPtr, "COL", 3) && textPtr[3] ) 	// display nation color bar in text
		{
			// skip over the word
			textPtr += 4;

			if( utf8_flag )
			{
				if( hasPrevChar && can_break_between(prevBreakClass, LINE_BREAK_OTHER) )
				{
					wordPtr = charPtr;
					wordX = 0;
				}
				prevBreakClass = LINE_BREAK_OTHER;
				hasPrevChar = 1;
			}

			if( x2 >= 0 && x+NATION_COLOR_BAR_WIDTH-1 > x2 )      // exceed right border x2
				newLine = 1;
			charWidth = NATION_COLOR_BAR_WIDTH;
		}

		//--------------- space character ------------------//

		else if( textChar == ' ' )
		{
			if( x+space_width > x2 )
				newLine = 1;
			charWidth = space_width;
			newWord = 1;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
		}

		//--------------- new line character ------------------//

		else if( textChar == '\n' )
		{
			newLine = 1;
			newWord = 1;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
		}

		//--------------- end of text character ------------------//

		else if( textChar == '\0' )
		{
			newLine = 1;
			newWord = 1;
			eot_flag = 1;
			prevBreakClass = LINE_BREAK_OTHER;
			hasPrevChar = 0;
		}

		//----------- display char ------------//

		else if( (fontInfo = get_glyph(textChar)) != NULL || (utf8_flag && textChar > 0xFF) )
		{
			if( utf8_flag )
			{
				int curBreakClass = line_break_class(textChar);

				if( hasPrevChar && can_break_between(prevBreakClass, curBreakClass) )
				{
					wordPtr = charPtr;
					wordX = 0;
				}

				prevBreakClass = curBreakClass;
				hasPrevChar = 1;
			}

			int checkWidth = fontInfo ? fontInfo->width : space_width;

			// character width = offset of next character - current offset

			if( x2 >= 0 && x+checkWidth-1 > x2 )      // exceed right border x2
			{
				newLine = 1;
				if( wordPtr == linePtr )
				{
					// hard break in the middle of this single word since it cannot fit in a single line
					wordPtr = charPtr;
					wordX = 0;
				}
			}
			if( fontInfo && fontInfo->width )
				charWidth = fontInfo->width;
			else
				charWidth = space_width; // hold place for char with missing glyph
		}

		if( charWidth )
		{
			x += charWidth + inter_char_space;
			wordX += charWidth + inter_char_space;
			charWidth = 0;
		}

		if( newWord )
		{
			wordPtr = textPtr;
			wordX = 0;
			newWord = 0;
		}

		if( newLine )
		{
			if( line_count >= startLine-1 )    // startLine start from 1
			{
				// align line width to exact boundary
				x -= wordX;
				x -= inter_char_space+1;
				// trim white space from the right
				const char *trim = wordPtr-1;
				while( trim > linePtr && *trim == ' ')
				{
					x -= space_width+inter_char_space;
					trim--;
				}

				if( dispFlag && x > 0 )
				{
					int x_line = x1;

					if( justify == RIGHT_JUSTIFY )
						x_line += x2-x;
					else if( justify == CENTER_JUSTIFY )
						x_line += (x2-x)/2;

					put_paragraph_line(x_line, y, linePtr, trim+1, &flag_under_line);
				}

				y += font_height + lineSpace;
				if( y + font_height - 1 > y2 )     // no further space for printing textPtr, end
					eot_flag = 1;
			}

			x = x1+wordX; // start with the portion of the next word
			linePtr = wordPtr;
			line_count++;
			newLine = 0;
		}
	}

#ifdef DEBUG_PARA_BOX
	IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
		(x2+x1)/2, 0, (x2+x1)/2, VGA_HEIGHT-1, V_YELLOW);
	IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
		x1, 0, x1, VGA_HEIGHT-1, V_RED);
	IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
		x2, 0, x2, VGA_HEIGHT-1, V_RED);
	IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
		x1, y1, x2, y1, V_RED);
	IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
		x1, y2, x2, y2, V_RED);
#endif

	//------------ finish displaying ----------------//

	if( dispFlag )
	{
		if( !Vga::use_back_buf )
			mouse.show_area();
	}

	next_text_ptr = wordPtr;    // point to any remaining text
	next_text_y   = y + font_height + lineSpace;
}
//---------- End of function Font::put_paragraph ------//


//--------- Begin of function Font::count_line ------//
//
// Count the no. of lines of textPtr can be displayed on the given area.
//
// int x1,y1,x2,y2 = area of the textPtr
// char* textPtr      = the textPtr to be put on screen
//
// <int lineSpace> = no. of pixel space between lines
//                   ( default : 0 )
//
// <int& dispLines>  = no. of lines can be displayed in the textPtr area
// <int& totalLines> = total no. of lines of the textPtr
//
void Font::count_line(int x1, int y1, int x2, int y2, const char *textPtr,
							 int lineSpace , int& dispLines, int& totalLines)
{
	dispLines =0;
	totalLines=0;

	while( *textPtr )    // if *textPtr==NULL means EOF
	{
		put_paragraph(x1, y1, x2, y2, textPtr, lineSpace, 1, 0);   // last 0-means don't display the textPtr, only returning the parameters for our calculating of line counts

		if( !dispLines )                  // only set once at the first time
			dispLines = line_count;

		totalLines += line_count;
		textPtr     = next_text_ptr;
	}
}
//---------- End of function Font::count_line ------//


//-------- Begin of function Font::d3_put --------//
//
// Display field description and field value
//
// <int>   x1,y1      = the coordination of the spinner description
// <char*> desStr     = the spinner description
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::d3_put(int x1, int y1, const char* desStr )
{
	int marginSpace = font_height/5;

	int x2 = x1+text_width(desStr)+marginSpace*2-1;

	vga_util.d3_panel_up( x1, y1, x2, y1+font_height+marginSpace*2-1 );

   put( x1+marginSpace, y1+marginSpace, desStr);

   return x2;
}
//--------- End of function Font::d3_put ---------//


//-------- Begin of function Font::d3_put --------//
//
// Display field description and field value.
// It will display the description on the center of the panel
//
// <int>   x1,y1      = the coordination of the panel
// <int>   x2,y2      =
// <char*> desStr     = the spinner description
//
void Font::d3_put(int x1, int y1, int x2, int y2, const char* desStr)
{
	int tx = x1 + ((x2-x1+1) - text_width(desStr))/2;
   int ty = y1 + ((y2-y1+1) - font_height)/2+1;

	vga_util.d3_panel_up( x1, y1, x2, y2);

   if( tx<x1+2 )
      tx=x1+2;

   put( tx, ty, desStr, 0, x2-2 );
}
//--------- End of function Font::d3_put ---------//


//-------- Begin of function Font::center_put --------//
//
// Display the textPtr on the center of the given area
//
// <int>   x1,y1   = the coordination of the panel
// <int>   x2,y2   =
// <char*> desStr  = the spinner description
// [char] clearBack = clear background with back_color or not
//                   (default : 0)
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::center_put(int x1, int y1, int x2, int y2, const char* desStr, char clearBack)
{
	int tx = x1 + ((x2-x1+1) - text_width(desStr))/2;
	int ty = y1 + ((y2-y1+1) - font_height)/2;

	if( tx<0 )
		tx=0;

	if( clearBack && !Vga::use_back_buf && tx>x1 )	// copy texture from the back buffer as the background color
		vga_util.blt_buf( x1, y1, tx-1, y2, 0 );

	return put( tx, ty, desStr, clearBack, x2 );
}
//--------- End of function Font::center_put ---------//


//-------- Begin of function Font::put_field --------//
//
// Display field description and field value
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>   x1,y1  = the coordination of the spinner description
// <char*> desStr = the spinner description
// <int>   x2     = the coordination of the spinner variable
// <int>   value  = value
//
// [int]   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//                  (default : 1 )
//
void Font::put_field(int x1, int y1, const char* desStr, int x2, int value, int format )
{
	vga_util.d3_panel_up( x1, y1, x2, y1+font_height+3 );

	put( x1+2, y1+2, desStr);
	put( x2+4, y1+2, misc.format(value,format) );
}
//--------- End of function Font::put_field ---------//


//-------- Begin of function Font::update_field --------//
//
// Update the value of the field which is previously displayed by
// Font::put_field()
//
// <int>   x1,y1  = the coordination of the field variable
// <int>   value  = value
//
// <int>   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//                  (default : 1 )
//
// <int>   x2     = the x2 (right border) of the field
//
void Font::update_field(int x1, int y1, int value, int format, int x2)
{
	if( x2<0 )
      x2 = x1+80;

   put( x1+4, y1+2, misc.format(value,format), 1, x2 );
}
//--------- End of function Font::update_field ---------//


//-------- Begin of function Font::field --------//
//
// Combine the function of put_field() and update_field()
// depending on the refreshFlag passed
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>   x1,y1  = the coordination of the spinner description
// <char*> desStr = the spinner description
// <int>   x2     = the coordination of the spinner variable
// <int>   value  = value
//
// <int>   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//
// <int> x2          = the x2 (right border) of the field
// <int> refreshFlag = refresh flag, either INFO_REPAINT or INFO_UPDATE
// [char*] helpCode  = help code
//
void Font::field(int xDes, int y1, const char* desStr, int xValue, int value,
					  int format, int xEnd, int refreshFlag, const char* helpCode)
{
	int x2;

	if( refreshFlag == INFO_REPAINT )
	{
		vga_util.d3_panel_up( xDes, y1, xValue, y1+font_height+3 );

		put( xDes+2  , y1+2, desStr);
		x2 = put( xValue+4, y1+2, misc.format(value,format) );
	}
	else
	{
		x2 = put( xValue+4, y1+2, misc.format(value,format), 1, xEnd );
	}

	if( helpCode )
		help.set_help(xDes, y1, x2, y1+font_height+3, helpCode );
}
//--------- End of function Font::field ---------//


//-------- Begin of function Font::put_field --------//
//
// Display field description and field value
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>    x1,y1  = the coordination of the spinner description
// <char*>  desStr = the spinner description
// <int>    x2     = the coordination of the spinner variable
// <double> value  = value
//
// [int]    format = 1 - 1,000,000 normal, with thousand separator
//                   2 - $1,000,000 add dollar sign, with thousand separator
//                   3 - 100% percentage
//                   (default : 1 )
//
void Font::put_field(int x1, int y1, const char* desStr, int x2, double value, int format)
{
	vga_util.d3_panel_up( x1, y1, x2, y1+font_height+3 );

	put( x1+2, y1+2, desStr);
	put( x2+4, y1+2, misc.format(value,format) );
}
//--------- End of function Font::put_field ---------//


//-------- Begin of function Font::update_field --------//
//
// Update the value of the field which is previously displayed by
// Font::put_field()
//
// <int>   x1,y1  = the coordination of the field variable
// <double>  value  = value
//
// <int>   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//                  (default : 1 )
//
// <int>   x2     = the x2 (right border) of the field
//
void Font::update_field(int x1, int y1, double value, int format, int x2)
{
	if( x2<0 )
      x2 = x1+80;

   put( x1+4, y1+2, misc.format(value,format), 1, x2 );
}
//--------- End of function Font::update_field ---------//


//-------- Begin of function Font::field --------//
//
// Combine the function of put_field() and update_field()
// depending on the refreshFlag passed
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>   x1,y1  = the coordination of the spinner description
// <char*> desStr = the spinner description
// <int>   x2     = the coordination of the spinner variable
// <double>  value  = value
//
// <int>   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//
// <int> x2          = the x2 (right border) of the field
// <int> refreshFlag = refresh flag, either INFO_REPAINT or INFO_UPDATE
// [char*] helpCode  = help code
//
void Font::field(int xDes, int y1, const char* desStr, int xValue, double value,
					  int format, int xEnd, int refreshFlag, char* helpCode )
{
	int x2;

   if( refreshFlag == INFO_REPAINT )
   {
		vga_util.d3_panel_up( xDes, y1, xValue, y1+font_height+3 );

      put( xDes+2  , y1+2, desStr);
      x2 = put( xValue+4, y1+2, misc.format(value,format) );
   }
   else
   {
		x2 = put( xValue+4, y1+2, misc.format(value,format), 1, xEnd );
	}

	if( helpCode )
		help.set_help(xDes, y1, x2, y1+font_height+3, helpCode );
}
//--------- End of function Font::field ---------//


//-------- Begin of function Font::put_field --------//
//
// Display field description and field value
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>   x1,y1  = the coordination of the spinner description
// <char*> desStr = the spinner description
// <int>   x2     = the coordination of the spinner variable
// <char*> value  = value
//
void Font::put_field(int x1, int y1, const char* desStr, int x2, const char* value)
{
	vga_util.d3_panel_up( x1, y1, x2, y1+font_height+3 );

   put( x1+2, y1+2, desStr);
   put( x2+4, y1+2, value);
}
//--------- End of function Font::put_field ---------//


//-------- Begin of function Font::update_field --------//
//
// Update the value of the field which is previously displayed by
// Font::put_field()
//
// <int>   x1,y1  = the coordination of the field variable
// <char*> value  = value
// <int>   x2     = the x2 (right border) of the field
//
void Font::update_field(int x1, int y1, const char* value, int x2)
{
	if( x2<0 )
      x2 = x1+80;

   put( x1+4, y1+2, value, 1, x2 );
}
//--------- End of function Font::update_field ---------//


//-------- Begin of function Font::field --------//
//
// Combine the function of put_field() and update_field()
// depending on the refreshFlag passed
//
// format - "Field : 999999" e.g. "List price : $92,232"
//
// <int>   x1,y1  = the coordination of the spinner description
// <char*> desStr = the spinner description
// <int>   x2     = the coordination of the spinner variable
// <char*> value  = value
//
// <int> x3          = the x3 (right border) of the field
// <int> refreshFlag = refresh flag, either INFO_REPAINT or INFO_UPDATE
// [char*] helpCode  = help code
//
void Font::field(int xDes, int y1, const char* desStr, int xValue, const char* value,
					  int xEnd, int refreshFlag, const char* helpCode )
{
	int x2;

	if( refreshFlag == INFO_REPAINT )
	{
		vga_util.d3_panel_up( xDes, y1, xValue, y1+font_height+3 );

		put( xDes+2  , y1+2, desStr);
		x2 = put( xValue+4, y1+2, value );
	}
	else
	{
		x2 = put( xValue+4, y1+2, value, 1, xEnd );
	}

	if( helpCode )
		help.set_help(xDes, y1, x2, y1+font_height+3, helpCode );
}
//--------- End of function Font::field ---------//


//-------- Begin of function Font::disp --------//
//
// Display a value and clear the background
//
// <int>   x1,y1  = the coordination of the field variable
// <int>   value  = value
//
// <int>   format = 1 - 1,000,000 normal, with thousand separator
//                  2 - $1,000,000 add dollar sign, with thousand separator
//                  3 - 100% percentage
//                  (default : 1 )
//
// <int>   x2     = the x2 (right border) of the field
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::disp(int x1, int y1, int value, int format, int x2)
{
	if( x2<0 )
      x2 = x1+80;

   int lastX = put( x1, y1, misc.format(value,format), 1, x2 );

   return lastX;
}
//--------- End of function Font::disp ---------//


//-------- Begin of function Font::disp --------//
//
// Display a value and clear the background
//
// <int>    x1,y1  = the coordination of the field variable
// <double> value  = value
//
// <int>    format = 1 - 1,000,000 normal, with thousand separator
//                   2 - $1,000,000 add dollar sign, with thousand separator
//                   3 - 100% percentage
//                   (default : 1 )
//
// <int>   x2      = the x2 (right border) of the field
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::disp(int x1, int y1, double value, int format, int x2)
{
	if( x2<0 )
      x2 = x1+80;

   int lastX = put( x1, y1, misc.format(value,format), 1, x2 );

   return lastX;
}
//--------- End of function Font::disp ---------//


//-------- Begin of function Font::disp --------//
//
// Display a value and clear the background
//
// <int>   x1,y1     = the coordination of the field variable
// <char*> textPtr   = pointer to the textPtr
// <int>   x2        = the x2 (right border) of the field
//
// Return : <int> lastX, the x coordination of the last pixel of last font
//
int Font::disp(int x1, int y1, const char* textPtr, int x2)
{
	if( x2<0 )
      x2 = x1+80;

	int lastX = put( x1, y1, textPtr, 1, x2 );

   return lastX;
}
//--------- End of function Font::disp ---------//


//--------- Begin of function Font::put_char_to_buffer ---------//
void Font::put_char_to_buffer(char* dest, int destPitch, int x, int y, uint32_t textChar)
{
	FontInfo* fontInfo = get_glyph(textChar);

	if( fontInfo )
	{
		char *fontBitmap = font_bitmap_buf + fontInfo->bitmap_offset;

		IMGbltTrans( dest, destPitch, x, y + fontInfo->offset_y, fontBitmap );
	}
}
//--------- End of function Font::put_char_to_buffer ---------//


//--------- Begin of function Font::put_to_buffer ---------//
void Font::put_to_buffer(char* dest, int destPitch, int x1, int y1, const char *text)
{
	int x2 = destPitch;			// width of buffer
#ifdef ENABLE_NLS
	text = locale_res.conv_str(cd, text);
#endif
	while( *text != '\0' && x1 < x2)
	{
		uint32_t textChar;
		int charSize = read_char(text, 4, utf8_flag, &textChar);

//#ifdef GERMAN
//		textChar = translate_german_char(textChar);
//#endif

		// --------- advance to next character------------//

		FontInfo* fontInfo = (textChar == ' ') ? NULL : get_glyph(textChar);
		int charWidth = fontInfo ? fontInfo->width : space_width;

		if( x1 + charWidth <= x2 )
		{
			if( fontInfo )
				IMGbltTrans( dest, destPitch, x1, y1 + fontInfo->offset_y,
					font_bitmap_buf + fontInfo->bitmap_offset );
		}

		x1 += charWidth + inter_char_space;
		text += charSize;
	}
}
//--------- End of function Font::put_to_buffer ---------//


//--------- Begin of function Font::center_put_to_buffer ---------//
void Font::center_put_to_buffer(char* dest, int destPitch, int x1, int y1, int x2, int y2, char *desStr)
{
	int tx = x1 + ((x2-x1) - text_width(desStr))/2;
   int ty = y1 + ((y2-y1) - font_height)/2;

   if( tx<0 )
		tx=0;

   put_to_buffer( dest, destPitch, tx, ty, desStr);
}
//--------- End of function Font::center_put_to_buffer ---------//


//--------- Begin of function Font::put_paragraph_line ---------//
//
// Line Render function for put_paragraph
//
void Font::put_paragraph_line(int x, int y, const char *textPtr, const char *textPtrEnd, char *flag_under_line)
{
	FontInfo* fontInfo;
	int       under_line_x1 = x;

	while( textPtr < textPtrEnd )
	{
		uint32_t textChar;
		textPtr += read_char(textPtr, textPtrEnd - textPtr, utf8_flag, &textChar);
//#ifdef GERMAN
//		textChar = translate_german_char(textChar);
//#endif

		//---------- control char: '_' -------------//

		if( textChar == '_' )       // e.g. _Title_, a line will be drawn under the word "Title"
		{
			if( *flag_under_line )    // current '_' is the closing one, the open '_' has appeared previously
			{
				IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
					under_line_x1, y+font_height, x, y+font_height, HYPER_FIELD_COLOR);
			}
			else
				under_line_x1 = x;

			*flag_under_line = !(*flag_under_line);
			continue;
		}

		//-------- control char: '~' -----------//

		else if( textChar == '~' )       // e.g. ~Captial~, the word "Capital" is a hyper-textPtred field, pressing on it will link to the topic "Capital"
		{
			// tracked in put_paragraph
			continue;
		}

		// --------- control word: @COL# (nation color) -----------//

		else if( textChar == '@' && textPtrEnd - textPtr >= 4 && !strncmp(textPtr, "COL", 3) ) 	// display nation color bar in text
		{
			// get nation color and skip over the word
			textChar = (unsigned char)textPtr[3];
			textPtr += 4;

			char colorCode = game.color_remap_array[textChar-ASCII_ZERO].main_color;

			nation_array.disp_nation_color(x, y+2, colorCode);

			x += NATION_COLOR_BAR_WIDTH;
		}

		//--------------- space character ------------------//

		else if( textChar == ' ' )
		{
			x += space_width;
		}

		//----------- display char ------------//

		else if( (fontInfo = get_glyph(textChar)) != NULL )
		{
			// character width = offset of next character - current offset

			if( fontInfo->width > 0 )
			{
//				if( flag_hyper_field )
//					mainColor = HYPER_FIELD_COLOR;

				IMGbltTrans( Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
					x,	y+fontInfo->offset_y, font_bitmap_buf + fontInfo->bitmap_offset );

				x += fontInfo->width;
			}
			else
			{
				// hold space for missing glyph
				x += space_width;
			}
		}
		else if( utf8_flag && textChar > 0xFF )
		{
			// hold space for missing Unicode glyph
			x += space_width;
		}
		x += inter_char_space;
	}

	if( *flag_under_line )    // under line not terminated yet, but need to draw under line for the end of this line
	{
		IMGbar(Vga::active_buf->buf_ptr(), Vga::active_buf->buf_pitch(),
			under_line_x1, y+font_height, x, y+font_height, HYPER_FIELD_COLOR);
	}
}
//--------- End of function Font::put_paragraph_line ---------//
