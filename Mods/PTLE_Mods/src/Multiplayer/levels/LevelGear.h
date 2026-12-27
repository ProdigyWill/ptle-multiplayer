#pragma once


class EIHarry;


// What a custom level gives everyone, so that it can count on it : all the items, the four quick
// ones ready, full health, and the skills Rising Strike, Heroic Dash, Smash Strike and Breakdance.
// They're only his in the level. What he had is kept aside and given back when he leaves, and
// whenever the game writes his things into his save.

	/// Called at each arrival (after a death too : it's a new Harry then). Takes note of what he
	/// had the first time.
void GiveGear( EIHarry* harry );

	/// Full health again (at a flag).
void Heal( EIHarry* harry );

	/// He's leaving, or has left : what isn't Harry's own (which items are his, the item swap) as it was.
void TakeGearBack();

	/// (Tests.) Is the level's gear his now ?
bool HasGear();

	/// (Tests.) Has he what he had before the level, no more and no less ? inSave : in the game's
	/// list of saved values, instead of on himself.
bool GearIsHisOwn( EIHarry* harry, bool inSave );

	/// (Tests.) Writes his things into that list, as the game does when it's saved, but no file.
	/// asTheGame : by the call the game makes, with our hook; else straight, as without the mod.
void WriteHisThings( EIHarry* harry, bool asTheGame );

	/// False : the save couldn't be kept from the level's things, and nothing was changed.
bool InstallGearHooks();
