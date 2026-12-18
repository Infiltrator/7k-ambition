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

//Filename    : OSFRMRES.CPP
//Description : Object Sprite Frame Resource

#include <OGAMESET.h>
#include <OSFRMRES.h>
#include <OMISC.h>
#include <unordered_map>
#include <string>

//-------- define file name -----------//

#define SPRITE_FRAME_DB    "SFRAME"


//-------- Begin of function SpriteFrameRes::init ---------//

void SpriteFrameRes::init()
{
	deinit();

	//------- load database information --------//

	load_info();

	init_flag=1;
}
//--------- End of function SpriteFrameRes::init ----------//


//-------- Begin of function SpriteFrameRes::deinit ---------//

void SpriteFrameRes::deinit()
{
	if( init_flag )
	{
		delete[] sprite_frame_array;
		civilian_sprites.deinit();

		init_flag=0;
	}
}
//--------- End of function SpriteFrameRes::deinit ----------//


//------- Begin of function SpriteFrameRes::load_info ---------//

void SpriteFrameRes::load_info()
{
	Database   		*dbSpriteFrame = game_set.open_db(SPRITE_FRAME_DB);
	SpriteFrameRec *frameRec;
	SpriteFrame 	*spriteFrame;
	int		  		i;

	sprite_frame_count = dbSpriteFrame->rec_count();
	sprite_frame_array = new SpriteFrame[sprite_frame_count];

	memset( sprite_frame_array, 0, sizeof(SpriteFrame)*sprite_frame_count );

	// Use the frame name so repeated poses and mirrored directions share art.
	// Older data installations without this archive retain the original sprites.
	std::unordered_map<std::string, short> poses;
	if( misc.is_file_exist(DIR_RES "CIVILIAN.RES") )
	{
		civilian_sprites.init(DIR_RES "CIVILIAN.RES", 1);
		for( int id=1; id<=civilian_sprites.rec_count; ++id )
			poses.emplace(civilian_sprites.data_name(id), id);
	}

	auto pose_id = [&poses](const char* key) -> short {
		auto found = poses.find(key);
		return found == poses.end() ? 0 : found->second;
	};

	//--------- read in frame information ---------//

	for( i=0 ; i<dbSpriteFrame->rec_count() ; i++ )
	{
		frameRec  = (SpriteFrameRec*) dbSpriteFrame->read(i+1);
		spriteFrame = sprite_frame_array+i;

		spriteFrame->offset_x = misc.atoi(frameRec->offset_x, frameRec->OFFSET_LEN);
		spriteFrame->offset_y = misc.atoi(frameRec->offset_y, frameRec->OFFSET_LEN);

		spriteFrame->width  = misc.atoi(frameRec->width , frameRec->WIDTH_LEN);
		spriteFrame->height = misc.atoi(frameRec->height, frameRec->HEIGHT_LEN);

		memcpy( &spriteFrame->bitmap_offset, frameRec->bitmap_offset, sizeof(uint32_t) );

		if( poses.empty() )
			continue;

		char name[SpriteFrameRec::FILE_NAME_LEN+1];
		misc.rtrim_fld(name, frameRec->file_name, SpriteFrameRec::FILE_NAME_LEN);
		spriteFrame->civilian_id = pose_id(name);
		// Only regular walk/idle poses have tool variants, e.g. CH-M2-1.
		if( spriteFrame->civilian_id && frameRec->action[0]=='M' && name[3]=='M' )
		{
			name[3] = 'H';
			spriteFrame->hammer_id = pose_id(name);
			name[3] = 'P';
			spriteFrame->pick_id = pose_id(name);
			name[3] = 'S';
			spriteFrame->scroll_id = pose_id(name);
		}
	}
}
//-------- End of function SpriteFrameRes::load_info ---------//


// Each record has a signed x/y anchor followed by a compressed ICN.
char* SpriteFrameRes::civilian_bitmap(int id, SpriteFrame& frame)
{
	char* record = civilian_sprites.get_data(id);
	frame.offset_x = record[0];
	frame.offset_y = record[1];
	memcpy(&frame.width, record+2, sizeof(frame.width));
	memcpy(&frame.height, record+4, sizeof(frame.height));
	return record+2;
}

#ifdef DYNARRAY_DEBUG_ELEMENT_ACCESS

//-------- Begin of function SpriteFrameRes::operator[] -------//

SpriteFrame* SpriteFrameRes::operator[](int recNo)
{
	if( recNo<1 || recNo>sprite_frame_count )
		err.run( "SpriteFrameRes::operator[]" );

	return sprite_frame_array+recNo-1;
}

//--------- End of function SpriteFrameRes::operator[] --------//

#endif
