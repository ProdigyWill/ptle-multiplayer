// Prop hunt's disguises : written by scripts/make-disguises.py from disguises.txt (don't edit by hand).
// { level, model, scale, lift, passable, name }

static const Disguise DISGUISES[] = {
	// Abandoned Cavern
	{ 0xEA667977, 0x9D10286D, 1.00F, 0.00F, false, "Fragile crate" },
	{ 0xEA667977, 0xFEC4DF04, 1.00F, 0.00F, false, "Metal crate" },
	{ 0xEA667977, 0xFA5FE9AB, 1.00F, 0.00F, false, "Porcupine crate" },
	{ 0xEA667977, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	// Altar of Huitaca
	{ 0x70EBFCA3, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x70EBFCA3, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x70EBFCA3, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x70EBFCA3, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x70EBFCA3, 0xBDD790D1, 1.00F, 0.00F, false, "Skull vase" },
	// Battered Bridge
	{ 0x69F0CDE2, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x69F0CDE2, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0x69F0CDE2, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x69F0CDE2, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	{ 0x69F0CDE2, 0x79582320, 1.00F, 0.00F, false, "Bird on a post" },
	// Bittenbinder's Camp
	{ 0x0EF63551, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x0EF63551, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x0EF63551, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x0EF63551, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	// Butterfly Glade
	{ 0xCD944049, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xCD944049, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xCD944049, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xCD944049, 0x2E901F07, 1.00F, 0.00F, false, "Torch" },
	// Cavern Lake
	{ 0x8B372E42, 0x37FA19D6, 1.00F, 0.00F, false, "Frosty post" },
	{ 0x8B372E42, 0x9ADD8452, 1.00F, 0.00F, false, "Penguin nest" },
	// Copacanti Lake
	{ 0x8147EA91, 0x37FA19D6, 1.00F, 0.00F, false, "Frosty post" },
	{ 0x8147EA91, 0x0C9EA592, 1.00F, 0.00F, false, "Stone drum" },
	{ 0x8147EA91, 0x8D758C1B, 1.00F, 0.00F, false, "Ice crystal" },
	// Crash Site
	{ 0xEE8F6900, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xEE8F6900, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0xEE8F6900, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xEE8F6900, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xEE8F6900, 0xB77C6CF4, 1.00F, 0.00F, false, "Vase rack" },
	{ 0xEE8F6900, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	// Crystal Cavern
	{ 0x0DDE5470, 0x9D10286D, 1.00F, 0.00F, false, "Fragile crate" },
	{ 0x0DDE5470, 0xFEC4DF04, 1.00F, 0.00F, false, "Metal crate" },
	{ 0x0DDE5470, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	// Fire-bombed Towers
	{ 0xF0F99C58, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xF0F99C58, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xF0F99C58, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xF0F99C58, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0xF0F99C58, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	{ 0xF0F99C58, 0x9D10286D, 1.00F, 0.00F, false, "Fragile crate" },
	// Flooded Courtyard
	{ 0xECC9D759, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xECC9D759, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xECC9D759, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xECC9D759, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0xECC9D759, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0xECC9D759, 0x95CCCD76, 1.00F, 0.00F, false, "TNT crate" },
	// Gates of El Dorado
	{ 0x93F89D45, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x93F89D45, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x93F89D45, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	// Great Tree
	{ 0x3292B6C9, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x3292B6C9, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x3292B6C9, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x3292B6C9, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	// Jungle Canyon
	{ 0xDEDA69BC, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xDEDA69BC, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xDEDA69BC, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	{ 0xDEDA69BC, 0x10B1C06C, 1.00F, 0.00F, false, "Tree trunk" },
	// Jungle Trail
	{ 0x7A9B3870, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x7A9B3870, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x7A9B3870, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x7A9B3870, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x7A9B3870, 0x01AFB0B6, 1.00F, 0.00F, true, "Leaf mound" },
	{ 0x7A9B3870, 0x10B1C06C, 1.00F, 0.00F, false, "Tree trunk" },
	// Ladder of Miles
	{ 0x619E1126, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x619E1126, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	// Mama-Oullo Tower
	{ 0x07ECCC35, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x07ECCC35, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x07ECCC35, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	// Mountain Sled Run
	{ 0x1B8833D3, 0x37FA19D6, 1.00F, 0.00F, false, "Frosty post" },
	{ 0x1B8833D3, 0x24F72FE6, 1.00F, 0.00F, false, "Snowman" },
	{ 0x1B8833D3, 0x888EFF30, 1.00F, 0.00F, false, "Stone column" },
	// Mouth of Inti
	{ 0xB8D5CE86, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xB8D5CE86, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0xB8D5CE86, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xB8D5CE86, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0xB8D5CE86, 0x95CCCD76, 1.00F, 0.00F, false, "TNT crate" },
	// Native Jungle
	{ 0x0AF1CCFF, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x0AF1CCFF, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x0AF1CCFF, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x0AF1CCFF, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x0AF1CCFF, 0x10B1C06C, 1.00F, 0.00F, false, "Tree trunk" },
	// Native Village
	{ 0x05AA726C, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x05AA726C, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x05AA726C, 0xB2597D0C, 1.00F, 0.00F, false, "Firewood" },
	{ 0x05AA726C, 0xDD4FA52B, 1.00F, 0.00F, false, "Clay pot" },
	{ 0x05AA726C, 0xACFEED6E, 1.00F, 0.00F, false, "Jug" },
	{ 0x05AA726C, 0x47C9566D, 1.00F, 0.00F, false, "Blue vase" },
	{ 0x05AA726C, 0xEC1FD7B5, 1.00F, 0.00F, false, "Fruit bowl" },
	{ 0x05AA726C, 0x03CB5DF0, 1.00F, 0.00F, false, "Straw bundle" },
	// Penguin Den
	{ 0x1553BBE1, 0x37FA19D6, 1.00F, 0.00F, false, "Frosty post" },
	{ 0x1553BBE1, 0x9ADD8452, 1.00F, 0.00F, false, "Penguin nest" },
	// Punchau Shrine
	{ 0x38C7AE7D, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x38C7AE7D, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x38C7AE7D, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0x38C7AE7D, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x38C7AE7D, 0x01E3C0B9, 1.00F, 0.00F, false, "Stone pedestal" },
	// Renegade Fort
	{ 0x0C1C3E47, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x0C1C3E47, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x0C1C3E47, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x0C1C3E47, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x0C1C3E47, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0x0C1C3E47, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	// Renegade Headquarters
	{ 0x1CB1432D, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x1CB1432D, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x1CB1432D, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x1CB1432D, 0xBDD790D1, 1.00F, 0.00F, false, "Skull vase" },
	{ 0x1CB1432D, 0x10B1C06C, 1.00F, 0.00F, false, "Tree trunk" },
	// St. Claire's Excavation Camp (Day)
	{ 0xBA9370DF, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xBA9370DF, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xBA9370DF, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0xBA9370DF, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0xBA9370DF, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	{ 0xBA9370DF, 0xFEC4DF04, 1.00F, 0.00F, false, "Metal crate" },
	{ 0xBA9370DF, 0x95CCCD76, 1.00F, 0.00F, false, "TNT crate" },
	{ 0xBA9370DF, 0xB45B1F6A, 1.00F, 0.00F, false, "Ventilated box" },
	// St. Claire's Excavation Camp (Night)
	{ 0x72AD42FA, 0x00601490, 1.00F, 0.00F, true, "Red-leaf bush" },
	{ 0x72AD42FA, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0x72AD42FA, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0x72AD42FA, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0x72AD42FA, 0xF1C21B53, 1.00F, 0.00F, false, "Coconut" },
	{ 0x72AD42FA, 0x9D10286D, 1.00F, 0.00F, false, "Fragile crate" },
	{ 0x72AD42FA, 0xFEC4DF04, 1.00F, 0.00F, false, "Metal crate" },
	{ 0x72AD42FA, 0x95CCCD76, 1.00F, 0.00F, false, "TNT crate" },
	{ 0x72AD42FA, 0xB45B1F6A, 1.00F, 0.00F, false, "Ventilated box" },
	// Statues of Ayar
	{ 0xA85A2793, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xA85A2793, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	// Turtle Monument
	{ 0x239A2165, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x239A2165, 0xBDD790D1, 1.00F, 0.00F, false, "Skull vase" },
	// Twin Outposts
	{ 0xE6B9138A, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0xE6B9138A, 0xC69C03AF, 1.00F, 0.00F, true, "Grass tuft" },
	{ 0xE6B9138A, 0x38B58053, 1.00F, 0.00F, true, "Leafy plant" },
	{ 0xE6B9138A, 0xB16C6955, 1.00F, 0.00F, true, "Big leafy plant" },
	{ 0xE6B9138A, 0xBDD790D1, 1.00F, 0.00F, false, "Skull vase" },
	// Underground Dam
	{ 0x9D6149E1, 0x62270AD3, 1.00F, 0.00F, false, "Stone post" },
	{ 0x9D6149E1, 0x9D10286D, 1.00F, 0.00F, false, "Fragile crate" },
	{ 0x9D6149E1, 0xFEC4DF04, 1.00F, 0.00F, false, "Metal crate" },
	{ 0x9D6149E1, 0x95CCCD76, 1.00F, 0.00F, false, "TNT crate" },
	// Valley of the Spirits
	{ 0x08E3C641, 0x37FA19D6, 1.00F, 0.00F, false, "Frosty post" },
	{ 0x08E3C641, 0x9ADD8452, 1.00F, 0.00F, false, "Penguin nest" },
	{ 0x08E3C641, 0xEBD7F4BC, 1.00F, 0.00F, false, "Ice boulder" },
	{ 0x08E3C641, 0x1E3DF943, 1.00F, 0.00F, false, "Stone block" },
};
static const int NUM_DISGUISES = 143;
