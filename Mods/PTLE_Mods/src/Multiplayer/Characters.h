// Characters
// Leech, Bittenbinder, Micay... as outfits, through Dave's PlayAsAnyone mod when it's
// installed. It holds Harry's character and poses whoever wears one : we only pick it,
// tell the others, and dress their puppets.

#pragma once

#include "util/common.h"

class EICharacter;


void FindPlayAsAnyone();                        // On Harry's first tick : every mod is loaded by then.
bool HavePlayAsAnyone();

int         CharacterCount();                   // 0 without PlayAsAnyone.
uint32_t    CharacterAt( int index );           // Its model CRC : how a character is named everywhere.
const char* CharacterName( uint32_t model );    // Null : not a character (or no PlayAsAnyone).
int         CharacterBones( uint32_t model );   // Its skeleton's bones (0 : not a character).

uint32_t ChosenCharacter();                     // PlayAsAnyone's choice for Harry (0 : Harry himself).
void     ChooseCharacter( uint32_t model );     // Worn from the next level load (0 : Harry again).
uint32_t WornCharacter( EICharacter* c );       // The character its model is (0 : none).
extern uint32_t g_myWornCharacter;              // The one Harry wears now : what the others are told.

bool DressCharacter( EICharacter* who, uint32_t model );   // A puppet : 0 undresses. False : can't.
void BeginCharacterRender( EICharacter* who );
void EndCharacterRender( EICharacter* who );
