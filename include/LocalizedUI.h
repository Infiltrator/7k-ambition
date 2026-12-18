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

//Filename    : LocalizedUI.h
//Description : Dynamic localized text overlays for bitmap-baked UI screens

#ifndef __LOCALIZEDUI_H
#define __LOCALIZEDUI_H

class VgaBuf;

void localize_main_menu_swords(char *menuBitmap, char *brightBitmap, char *darkBitmap);
void localize_single_player_swords(char *menuBitmap, char *brightBitmap, char *darkBitmap, int isSwrd4);
void localize_ingame_menu(VgaBuf *buf, int menuX1, int menuY1);
void localize_options_menu(VgaBuf *buf);
void localize_spg_page(VgaBuf *buf, int optionMode);
void localize_button3d(VgaBuf *buf, int x1, int y1, int x2, int y2, const char *buttonName, int pushedFlag);

#endif
