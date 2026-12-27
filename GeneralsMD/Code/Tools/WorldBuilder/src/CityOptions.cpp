/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// CityOptions.cpp
// Options panel of the city tool.

#include "StdAfx.h"
#include "resource.h"
#include "CityOptions.h"
#include "Common/GlobalData.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/TerrainRoads.h"

#define CITY_SECTION "CityOptionPanel"
#define CITY_SETS_FILE "CitySets.ini"
#define CITY_SETS_OLD_FILE "CitySets_old.ini"

#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif

CityOptions *CityOptions::m_staticThis = NULL;
std::vector<CitySet> CityOptions::m_sets;
Int CityOptions::m_currentSet = -1;

static const char *const s_layoutNames[] = { "Grid", "Linear", "Irregular", "Super blocks", "Radial", "Metropolis", "Ring road" };
static const Int s_layouts[] = { CITY_GRID, CITY_LINEAR, CITY_IRREGULAR, CITY_SUPERBLOCKS, CITY_RADIAL, CITY_METROPOLIS, CITY_RING };
#define NUM_LAYOUTS 7
static const char *const s_cornerNames[] = { "Broad curve", "Tight curve", "Angled" };
static const char *const NO_SIDEWALK = "(None)";
static const char *const SAME_ROAD = "(Same as road)";
static const char *const NO_ROAD = "(None)";
static const char *const LANDMARK_PREFIX = "Landmark ";

// The sets of the tool. CitySets.ini starts as a copy of these, and the Reset button makes it one again.
// One string per section: the compiler has a limit on the length of a string.
static const char *const s_defaultSets[] =
{
	"; City sets of the WorldBuilder City tool. Each [section] is a set. Add your own sets, then press\r\n"
	"; Reload in the City panel.\r\n"
	";\r\n"
	"; Road = road type of the streets, picked when the set is chosen (the panel can change it)\r\n"
	"; MainRoad = road type of the main streets (empty: the same as Road). Other road types never join\r\n"
	";   it: they stop at its edge.\r\n"
	"; AlleyRoad = road type of the alleys through the blocks\r\n"
	"; ParkingRoad = road type of the lines of the parking blocks\r\n"
	"; Sidewalk = road type laid along both sides of the roads, touching them\r\n"
	"; SidewalkOffset = from the edge of the road to the middle of the sidewalk (empty: the sidewalk\r\n"
	";   touches the road). Only used with the set's own Sidewalk.\r\n"
	"; EndCaps = 1: streets that stop at a main road of another type get an end cap\r\n"
	"; BuildingAngle = degrees added to the facing of every building (0: the object's front faces the road)\r\n"
	"; LightAngle = the same for the street lights\r\n"
	"; Building, Trash, Bush, Light, Car, StreetProp = object name, then optional weight and extra degrees\r\n"
	";   Building = AsianOffice01, 3, 90   (picked 3 times as often, turned 90 degrees more)\r\n"
	";   The same key can be written many times.\r\n"
	"; Landmark = name of a [Landmark ...] section, then optional weight. A landmark takes a whole block\r\n"
	";   it fits in, each one at most once per town.\r\n"
	"; Wall, WallCorner, WallGate = pieces of the walls around the walled blocks (Walls % in the panel),\r\n"
	";   like Building. No WallGate: the gates are openings one wall piece wide.\r\n"
	";   WallLength = length of one wall piece (empty: from the object), WallAngle =\r\n"
	";   degrees added to the wall pieces (0: the object's x along the wall). WallOffset = how far the\r\n"
	";   wall and gate pieces sit outside the corner pieces.\r\n"
	"; Market = stalls, carts and crates of a walled block: with these, walled blocks are markets.\r\n"
	";\r\n"
	"; [Landmark Name] sections are not sets: they are groups of objects always placed together.\r\n"
	";   Piece = object name, x, y, degrees   (spot and turn from the middle of the landmark)\r\n"
	"\r\n",

	"[Generic City]\r\n"
	"Road = FourLane\r\n"
	"AlleyRoad = TwoLane\r\n"
	"ParkingRoad = ParkingLines\r\n"
	"Sidewalk = Sidewalk\r\n"
	"BuildingAngle = 0\r\n"
	"LightAngle = 90\r\n"
	"Building = AsianApartment01, 3\r\n"
	"Building = AsianArcade, 2\r\n"
	"Building = AsianBank\r\n"
	"Building = AsianElectricRetail, 2\r\n"
	"Building = AsianHotel01, 2\r\n"
	"Building = AsianNightClub\r\n"
	"Building = AsianOffice01, 3\r\n"
	"Building = AsianOffice02, 3\r\n"
	"Building = AsianRetailStore01, 3\r\n"
	"Building = AsianRetailStore02, 3\r\n"
	"Building = ChinaRetail01, 3\r\n"
	"Building = ChinaRetail02, 3\r\n"
	"Building = ChinaRetail03, 3\r\n"
	"Building = CivilianHighrise01\r\n"
	"Building = CivilianHighrise02\r\n"
	"Building = EuroHighrise\r\n"
	"Building = EuropeanParkingGarage\r\n"
	"Building = InternationalHotel01\r\n"
	"Building = AsianMegaMall01\r\n"
	"Building = AsianSkyScraper01\r\n"
	"Building = AsiaGovernmentBuilding\r\n"
	"Trash = TrashPaper01\r\n"
	"Trash = TrashPaper02\r\n"
	"Trash = TrashPaper03\r\n"
	"Trash = TrashPile02\r\n"
	"Trash = Tire\r\n"
	"Bush = Bush15, 4\r\n"
	"Bush = ArborVitae02, 2\r\n"
	"Bush = TreeBonsai01\r\n"
	"Bush = TreeBonsai02\r\n"
	"Bush = TreeCherryBlossom01\r\n"
	"Light = AsianStreetLight\r\n"
	"Car = CarAsian1, 3\r\n"
	"Car = CarAsian2, 3\r\n"
	"Car = CarSedan01, 2\r\n"
	"Car = CarCompact\r\n"
	"Car = CarTaxiCab05, 2\r\n"
	"Car = CarSUV01\r\n"
	"Car = CarEuroVan1\r\n"
	"StreetProp = ParkBench, 3\r\n"
	"StreetProp = AsianPhoneBooth, 2\r\n"
	"StreetProp = BusStop\r\n"
	"StreetProp = AsianTrashDumpster, 2\r\n"
	"Landmark = Soccer Stadium\r\n"
	"Wall = ChainLinkFence06\r\n"
	"WallLength = 27\r\n"
	"\r\n",

	"[Middle East Town]\r\n"
	"Road = TwoLaneOld2\r\n"
	"AlleyRoad = Sidewalk2\r\n"
	"Sidewalk = Sidewalk3\r\n"
	"SidewalkOffset = 1\r\n"
	"BuildingAngle = 90\r\n"
	"LightAngle = 0\r\n"
	"Building = StanApartment01, 2\r\n"
	"Building = StanApartment02, 3, 180\r\n"
	"Building = StanApartmentSingle01\r\n"
	"Building = StanConvenienceStore01, 2\r\n"
	"Building = StanConvenienceStore02, 2, 180\r\n"
	"Building = StanHotel01, 2\r\n"
	"Building = StanRestaurant01, 2\r\n"
	"Building = StanRestaurant02, 3\r\n"
	"Building = StanSmallRetail01, 3\r\n"
	"Building = StanSmallRetail02, 2, 90\r\n"
	"Building = StanSmallRetail03, 3\r\n"
	"Building = StanGasStation\r\n"
	"Building = StanSchoolhouse02\r\n"
	"Building = StanTallTower\r\n"
	"Building = StanTownHall01, 1, -90\r\n"
	"Building = StanSovietOffice01, 1, 90\r\n"
	"Building = StanSovietOffice02, 1, -90\r\n"
	"Building = MogadishuHouse01, 2, 180\r\n"
	"Building = MogadishuHouse02, 1, 90\r\n"
	"Building = MogadishuHouse03, 1, 180\r\n"
	"Building = MogadishuHouse05\r\n"
	"Building = MogadishuHouse06, 1, 180\r\n"
	"Building = MogadishuHouse07\r\n"
	"Building = MogadishuHouse08, 1, 180\r\n"
	"Building = MogadishuHouse09, 2\r\n"
	"Building = MogadishuHouse10, 2\r\n"
	"Building = MogadishuHouse11, 2\r\n"
	"Building = MogadishuHouse12, 2\r\n"
	"Building = MogadishuHouse17\r\n"
	"Building = MogadishuShop02, 2, 180\r\n"
	"Building = MogadishuSmallApartment\r\n"
	"Building = MogadishuGarage, 1, 180\r\n"
	"Building = MogadishuGarage02\r\n"
	"Building = MogadishuHighrise01, 1, -90\r\n"
	"Building = MogadishuHighrise02, 1, -90\r\n"
	"Building = MogadishuHighrise03, 2, -90\r\n"
	"Building = IndustrialBuilding01\r\n"
	"Building = IndustrialBuilding02\r\n"
	"Trash = TrashPaper01\r\n"
	"Trash = TrashPaper02\r\n"
	"Trash = TrashPaper03\r\n"
	"Trash = TrashPile02\r\n"
	"Trash = Tire\r\n"
	"Trash = Tire02\r\n"
	"Trash = Barrel\r\n"
	"Trash = BigWoodenBarrels\r\n"
	"Trash = Crate\r\n"
	"Trash = Crate01\r\n"
	"Trash = Crate02\r\n"
	"Trash = StackedBoxes\r\n"
	"Trash = WoodBeams01\r\n"
	"Bush = Bush03, 4\r\n"
	"Bush = TreePalm1, 3\r\n"
	"Bush = TreePalm1short, 2\r\n"
	"Bush = TreePalm2\r\n"
	"Bush = TreeDogwood1, 2\r\n"
	"Bush = ArborVitae01\r\n"
	"Car = CarBug2, 2\r\n"
	"Car = CarCamaro\r\n"
	"Car = CarCompact\r\n"
	"Car = CarLuxury01\r\n"
	"Car = CarSUV01\r\n"
	"Car = CarScrap, 2\r\n"
	"StreetProp = MarketVender01\r\n"
	"StreetProp = MarketVender02, 2\r\n"
	"StreetProp = MarketVender03, 2\r\n"
	"StreetProp = Cart, 2\r\n"
	"StreetProp = FoodCart\r\n"
	"StreetProp = ParkBench\r\n"
	"StreetProp = VendingMachine\r\n"
	"StreetProp = BusStop\r\n"
	"StreetProp = Dumpster\r\n"
	"StreetProp = MogadishuWell\r\n"
	"StreetProp = StreetSign04\r\n"
	"Landmark = Soccer Stadium\r\n"
	"Wall = StoneWall06\r\n"
	"WallCorner = StoneWall06_Corner\r\n"
	"WallGate = StoneWall06_Arch\r\n"
	"WallLength = 30\r\n"
	"WallOffset = 3.6\r\n"
	"Market = MarketVender01, 2\r\n"
	"Market = MarketVender02, 3\r\n"
	"Market = MarketVender03, 2\r\n"
	"Market = Cart, 2\r\n"
	"Market = FoodCart\r\n"
	"Market = JunkDealer\r\n"
	"Market = Tent\r\n"
	"Market = Crate\r\n"
	"Market = Crate01\r\n"
	"Market = Crate02\r\n"
	"Market = BigWoodenBarrels, 2\r\n"
	"Market = Barrel\r\n"
	"Market = SalvageCrate\r\n"
	"\r\n",

	"[American Town]\r\n"
	"Road = Cobblestone\r\n"
	"MainRoad = TwoLaneDark\r\n"
	"AlleyRoad = GravelRoad\r\n"
	"ParkingRoad = ParkingLines\r\n"
	"Sidewalk = Sidewalk\r\n"
	"EndCaps = 1\r\n"
	"BuildingAngle = 0\r\n"
	"LightAngle = 90\r\n"
	"Building = StanSmallRetail01, 3, 90\r\n"
	"Building = StanSmallRetail03, 3, 90\r\n"
	"Building = StanApartment02, 3, 90\r\n"
	"Building = StanApartmentSingle01, 2, 90\r\n"
	"Building = StanHotel01, 2, 90\r\n"
	"Building = StanHotel02, 1, 90\r\n"
	"Building = StanRestaurant01, 1, 90\r\n"
	"Building = StanRestaurant02, 1, 90\r\n"
	"Building = StanConvenienceStore01, 1, 90\r\n"
	"Building = StanGasStation, 1, 90\r\n"
	"Building = ConvienceStore, 3\r\n"
	"Building = GasStation, 1, 90\r\n"
	"Building = MogadishuHighrise01, 2\r\n"
	"Building = MogadishuHighrise02, 3, 180\r\n"
	"Building = MogadishuHighrise03, 2\r\n"
	"Building = MogadishuHouse01, 2, 90\r\n"
	"Building = MogadishuShop01, 1, -90\r\n"
	"Building = MogadishuShop02, 2, -90\r\n"
	"Building = MogadishuGarage, 1, -90\r\n"
	"Building = AsianApartment01, 2\r\n"
	"Building = AsiaApartment02, 2\r\n"
	"Building = AsianApartmentUnit, 2, -90\r\n"
	"Building = AsianApartmentSingle01, 1, -90\r\n"
	"Building = AsianBank\r\n"
	"Building = AsianElectricRetail\r\n"
	"Building = AsianOffice01, 1, -90\r\n"
	"Building = CivilianHighrise01, 1, -90\r\n"
	"Building = CivilianHighrise02\r\n"
	"Building = GermanPub02, 1, 180\r\n"
	"Building = IndustrialBuilding01, 1, 90\r\n"
	"Building = IndustrialBuilding02, 1, 90\r\n"
	"Building = SovietBuilding, 1, -90\r\n"
	"Building = SovietRadioBuilding, 1, 180\r\n"
	"Building = VehicleHanger01\r\n"
	"Trash = TrashPaper01\r\n"
	"Trash = TrashPaper02\r\n"
	"Trash = TrashPaper03\r\n"
	"Trash = TirePile\r\n"
	"Trash = StackedBoxes\r\n"
	"Trash = Crate\r\n"
	"Trash = BigWoodenBarrels\r\n"
	"Bush = TreeOakFall3, 6\r\n"
	"Bush = TreePine, 4\r\n"
	"Bush = TreePine2, 3\r\n"
	"Bush = TreeSpruce, 2\r\n"
	"Bush = TreePine3\r\n"
	"Bush = TreeDogwood8\r\n"
	"Bush = TreeCherryBlossom02\r\n"
	"Bush = Hedge1\r\n"
	"Light = StreetLamp03\r\n"
	"Car = CarLuxury03, 3\r\n"
	"Car = CarSUV01, 2\r\n"
	"Car = CarCamaro, 2\r\n"
	"Car = CarAsian1, 2\r\n"
	"Car = CarAsian2\r\n"
	"Car = CarLuxury01\r\n"
	"Car = CarLuxury02\r\n"
	"Car = CarSedan01\r\n"
	"Car = CarCompact\r\n"
	"Car = CarBug2\r\n"
	"Car = CarSwatchEuro\r\n"
	"Car = CarTaxiCab02\r\n"
	"Car = CarScrap\r\n"
	"StreetProp = ParkBench, 3, 90\r\n"
	"StreetProp = BusStop02, 2, 90\r\n"
	"StreetProp = BikeRack, 3\r\n"
	"StreetProp = PhoneBooth, 2\r\n"
	"StreetProp = FireHydrantRed, 3\r\n"
	"StreetProp = TrashCanA, 2\r\n"
	"StreetProp = MailBox, 1, 90\r\n"
	"StreetProp = VendingMachine, 1, 90\r\n"
	"StreetProp = ParkingMeter\r\n"
	"StreetProp = Dumpster, 1, 90\r\n"
	"Landmark = Town Park, 2\r\n"
	"Landmark = Soccer Stadium\r\n"
	"Wall = BrickWall04\r\n"
	"WallLength = 38\r\n"
	"\r\n",

	"[Landmark Town Park]\r\n"
	"Piece = ParkPavilion, 0, 0, -45\r\n"
	"Piece = ParkBench, 35, 20, 178\r\n"
	"Piece = TreePine, -33, 7, 26\r\n"
	"Piece = TreePine3, -26, 21, -110\r\n"
	"Piece = TreePine2, -50, -23, 37\r\n"
	"Piece = TreeSpruce, -50, 21, -154\r\n"
	"Piece = TreePine2, 64, 15, -133\r\n"
	"Piece = TreeSpruce, 81, -19, -158\r\n"
	"Piece = TreePine2, 91, -4, 26\r\n"
	"Piece = TreePine2, 23, -23, -134\r\n"
	"\r\n",

	"[Tropical Harbor]\r\n"
	"Road = TwoLaneDark\r\n"
	"MainRoad = FourLaneDark\r\n"
	"AlleyRoad = SandRoad1\r\n"
	"ParkingRoad = ParkingLines\r\n"
	"Sidewalk = Sidewalk2\r\n"
	"SidewalkOffset = 5\r\n"
	"BuildingAngle = 0\r\n"
	"LightAngle = 90\r\n"
	"Building = AmericanHome01, 2\r\n"
	"Building = AmericanHome02, 2, 180\r\n"
	"Building = AmericanShop01, 3\r\n"
	"Building = AmericanShop02, 3, 180\r\n"
	"Building = AmericanFastFood, 2, 180\r\n"
	"Building = AmericanGasStation, 1, -90\r\n"
	"Building = WaterfrontWherehouse01, 2, -90\r\n"
	"Building = WaterfrontWherehouse02, 2, 180\r\n"
	"Building = QuonsetHut01, 1, 180\r\n"
	"Building = MogadishuSmallApartment, 3\r\n"
	"Building = MogadishuHouse01, 2, 90\r\n"
	"Building = MogadishuHouse09, 1, 90\r\n"
	"Building = MogadishuHouse11, 1, 90\r\n"
	"Building = MogadishuHouse12, 1, 90\r\n"
	"Building = MogadishuHighrise01\r\n"
	"Building = MogadishuHighrise03, 2\r\n"
	"Building = EuroHighrise2, 2, -90\r\n"
	"Building = CivilianHighrise02, 1, -90\r\n"
	"Building = AsianDealership\r\n"
	"Building = AsianElectricRetail\r\n"
	"Building = AsiaApartment02\r\n"
	"Building = ConvienceStore\r\n"
	"Building = EnglishTVStatio\r\n"
	"Trash = TrashPaper01\r\n"
	"Trash = TrashPaper02\r\n"
	"Trash = TrashPaper03\r\n"
	"Trash = Barrel, 2\r\n"
	"Trash = TirePile\r\n"
	"Trash = Crate\r\n"
	"Trash = CargoNet\r\n"
	"Bush = TreePalm1short, 6\r\n"
	"Bush = TreePalm03, 4\r\n"
	"Bush = TreePalm2short, 3\r\n"
	"Bush = TreePalm2, 2\r\n"
	"Bush = TreePalm04, 2\r\n"
	"Bush = Hedge1\r\n"
	"Light = StreetLamp03\r\n"
	"Car = CarSUV01, 3\r\n"
	"Car = CarSport02, 2\r\n"
	"Car = CarSport01, 2\r\n"
	"Car = CarCompact, 2\r\n"
	"Car = CarAsian1\r\n"
	"Car = CarAsian2\r\n"
	"Car = CarSedan01\r\n"
	"Car = CarCamaro\r\n"
	"Car = CarBug3\r\n"
	"Car = CarEuroVan1\r\n"
	"Car = CarTaxiCab01\r\n"
	"StreetProp = ParkBench, 3, 90\r\n"
	"StreetProp = SidewalkCafeSet, 2\r\n"
	"StreetProp = FoodCart, 2\r\n"
	"StreetProp = MarketVender01\r\n"
	"StreetProp = MarketVender02\r\n"
	"StreetProp = MarketVender03\r\n"
	"StreetProp = TrashCanA, 2\r\n"
	"StreetProp = TrashDumpster\r\n"
	"StreetProp = BikeRack\r\n"
	"Landmark = Drive-In Cinema, 2\r\n"
	"Landmark = Soccer Stadium\r\n"
	"Wall = StoneWall02\r\n"
	"WallLength = 30\r\n"
	"\r\n",

	"[Landmark Drive-In Cinema]\r\n"
	"Piece = AmericanDriveInScreen, 0, 0, 0\r\n"
	"Piece = AmericanDriveInSpeaker, -88, -99, -176\r\n"
	"Piece = AmericanDriveInSpeaker, -53, -99, 175\r\n"
	"Piece = AmericanDriveInSpeaker, -18, -99, 180\r\n"
	"Piece = AmericanDriveInSpeaker, 17, -99, -176\r\n"
	"Piece = AmericanDriveInSpeaker, 52, -99, 175\r\n"
	"Piece = AmericanDriveInSpeaker, 87, -99, 180\r\n"
	"Piece = AmericanDriveInSpeaker, -87, -155, -176\r\n"
	"Piece = AmericanDriveInSpeaker, -52, -155, 175\r\n"
	"Piece = AmericanDriveInSpeaker, -18, -155, 180\r\n"
	"Piece = AmericanDriveInSpeaker, 17, -155, -176\r\n"
	"Piece = AmericanDriveInSpeaker, 52, -155, 175\r\n"
	"Piece = AmericanDriveInSpeaker, 87, -155, 180\r\n"
	"\r\n",

	"[European Town]\r\n"
	"Road = Cobblestone\r\n"
	"MainRoad = TwoLaneDark\r\n"
	"AlleyRoad = GravelRoad\r\n"
	"ParkingRoad = ParkingLines\r\n"
	"Sidewalk = Sidewalk\r\n"
	"EndCaps = 1\r\n"
	"BuildingAngle = 0\r\n"
	"LightAngle = 90\r\n"
	"Building = GermanTownHouse1, 6, 90\r\n"
	"Building = GermanTownHouse2, 5, 90\r\n"
	"Building = GermanPub01, 2, 90\r\n"
	"Building = GermanPub02, 3, 90\r\n"
	"Building = GermanCotage01, 2, 90\r\n"
	"Building = Chalet, 1\r\n"
	"Building = Chalet2, 1, 180\r\n"
	"Building = Chalet3, 1\r\n"
	"Building = CBGerbl01\r\n"
	"Building = CBGerbl04, 3\r\n"
	"Building = CBGerbl06\r\n"
	"Building = GermanTownHall, 1, 180\r\n"
	"Building = GermanMuseum\r\n"
	"Building = EnglishTVStatio, 1, -90\r\n"
	"Building = StanSchoolhouse02\r\n"
	"Building = CivilianHighrise01\r\n"
	"Trash = TrashPaper01\r\n"
	"Trash = TrashPaper02\r\n"
	"Trash = TrashPaper03\r\n"
	"Trash = CementChunks01\r\n"
	"Bush = TreeOakFall1, 4\r\n"
	"Bush = TreeOakFall4, 4\r\n"
	"Bush = TreeOakFall2, 3\r\n"
	"Bush = TreeOakFall6, 3\r\n"
	"Bush = TreeOak1, 2\r\n"
	"Bush = TreeMaple06\r\n"
	"Bush = TreeCherryBlossom01\r\n"
	"Bush = TreeCherryBlossom02\r\n"
	"Bush = ArborVitae01, 2\r\n"
	"Bush = ArborVitae02\r\n"
	"Light = StreetLamp, 2\r\n"
	"Light = OldStreetLamppost\r\n"
	"Car = CarEuroVan1, 2\r\n"
	"Car = CarEuroVan2\r\n"
	"Car = CarSwatchEuro, 3\r\n"
	"Car = CarCompact, 3\r\n"
	"Car = CarLuxury01\r\n"
	"Car = CarSUV01\r\n"
	"Car = CarCamaro\r\n"
	"StreetProp = ParkBench, 3, 90\r\n"
	"StreetProp = FoodCart02\r\n"
	"StreetProp = MarketVender03\r\n"
	"StreetProp = JunkDealerStand\r\n"
	"StreetProp = VendingMachine, 1, 90\r\n"
	"StreetProp = StatueAngel, 1, 90\r\n"
	"Landmark = Fountain Square, 2\r\n"
	"Landmark = Graveyard\r\n"
	"Landmark = Soccer Stadium\r\n"
	"Wall = PicketFence02\r\n"
	"WallLength = 30\r\n"
	"\r\n",

	"[Landmark Fountain Square]\r\n"
	"Piece = Fountain2, 0, 0, 0\r\n"
	"Piece = ParkBench, 22, 25, -45\r\n"
	"Piece = ParkBench, -20, -21, 135\r\n"
	"Piece = ParkBench, -29, 26, 45\r\n"
	"Piece = TreeOakFall3, -40, -9, 0\r\n"
	"Piece = TreeOakFall2, -35, 53, 0\r\n"
	"Piece = TreeOakFall6, 32, 39, 0\r\n"
	"Piece = TreeCherryBlossom01, 14, -68, 0\r\n"
	"Piece = TreeCherryBlossom01, 71, -13, 0\r\n"
	"\r\n",

	"[Landmark Graveyard]\r\n"
	"Piece = Crypt01, 0, 0, 0\r\n"
	"Piece = Tombs, 47, -49, 2\r\n"
	"Piece = Tombs, -42, -2, 2\r\n"
	"Piece = Tombs, 46, 2, 2\r\n"
	"Piece = Tombs, -45, 62, 2\r\n"
	"Piece = Tombs, -66, -64, 2\r\n"
	"Piece = Tombs, 62, 64, 2\r\n"
	"Piece = ArborVitae02, -12, 33, 47\r\n"
	"Piece = ArborVitae02, 12, 30, 47\r\n"
	"Piece = ArborVitae02, -23, 16, 47\r\n"
	"Piece = ArborVitae02, -22, -3, 47\r\n"
	"Piece = ArborVitae02, -22, -23, 47\r\n"
	"Piece = ArborVitae02, 26, 17, 47\r\n"
	"Piece = ArborVitae02, 24, 0, 47\r\n"
	"Piece = ArborVitae02, 23, -18, 47\r\n"
	"Piece = StatueAngel, -90, -11, -90\r\n"
	"Piece = StatueAngel, -90, 44, -92\r\n"
	"Piece = StatueAngel, 86, 45, 88\r\n"
	"Piece = StatueAngel, 86, -11, 85\r\n"
	"Piece = StatueAngel, 26, -100, 2\r\n"
	"Piece = StatueAngel, -30, -101, 2\r\n"
	"Piece = PicketFence02, -92, -57, 90\r\n"
	"Piece = PicketFence02, -92, -28, 90\r\n"
	"Piece = PicketFence02, -91, 61, 90\r\n"
	"Piece = PicketFence02, 86, -57, 90\r\n"
	"Piece = PicketFence02, 86, -27, 90\r\n"
	"Piece = PicketFence02, 86, 61, 90\r\n"
	"\r\n",

	"[Landmark Soccer Stadium]\r\n"
	"Piece = SoccerStadiumField, 0, 0, 0\r\n"
	"Piece = SoccerStadiumGoal, -76, 2, 0\r\n"
	"Piece = SoccerStadiumGoal, 76, 2, 180\r\n"
	"Piece = SoccerStadiumSideBleachers, -119, -32, 0\r\n"
	"Piece = SoccerStadiumSideBleachers, -119, 32, 0\r\n"
	"Piece = SoccerStadiumSideBleachers, 117, -32, 180\r\n"
	"Piece = SoccerStadiumSideBleachers, 117, 32, 180\r\n"
	"Piece = SoccerStadiumSideBleachers, -64, -86, 90\r\n"
	"Piece = SoccerStadiumSideBleachers, 63, -86, 90\r\n"
	"Piece = SoccerStadiumSideBleachers, -65, 86, -90\r\n"
	"Piece = SoccerStadiumSideBleachers, 63, 86, -90\r\n"
	"Piece = SoccerStadiumBleacherEnd, 108, 78, -90\r\n"
	"Piece = SoccerStadiumBleacherEnd, 109, -78, 180\r\n"
	"Piece = SoccerStadiumBleacherEnd, -110, -78, 90\r\n"
	"Piece = SoccerStadiumBleacherEnd, -111, 77, 0\r\n"
	"Piece = SoccerStadiumEntrance, 0, 86, -90\r\n"
	"Piece = SoccerStadiumEntrance, 0, -87, 90\r\n"
	"Piece = SoccerStadiumLight, 117, 87, -135\r\n"
	"Piece = SoccerStadiumLight, 139, 0, 180\r\n"
	"Piece = SoccerStadiumLight, 117, -87, 135\r\n"
	"Piece = SoccerStadiumLight, 29, -109, 90\r\n"
	"Piece = SoccerStadiumLight, -30, -109, 90\r\n"
	"Piece = SoccerStadiumLight, -120, -88, 45\r\n"
	"Piece = SoccerStadiumLight, -141, 0, 0\r\n"
	"Piece = SoccerStadiumLight, -120, 87, -45\r\n"
	"Piece = SoccerStadiumLight, -30, 108, -90\r\n"
	"Piece = SoccerStadiumLight, 29, 108, -90\r\n",
};
#define NUM_DEFAULT_SETS (sizeof(s_defaultSets) / sizeof(s_defaultSets[0]))

CityOptions::CityOptions(CWnd* pParent /*=NULL*/) :
	m_updating(false)
{
}

void CityOptions::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CityOptions, COptionsPanel)
	ON_CBN_SELCHANGE(IDC_CITY_SET, OnSetChanged)
	ON_BN_CLICKED(IDC_CITY_EDIT_SETS, OnEditSets)
	ON_BN_CLICKED(IDC_CITY_RELOAD_SETS, OnReloadSets)
	ON_BN_CLICKED(IDC_CITY_RESET_SETS, OnResetSets)
	ON_BN_CLICKED(IDC_CITY_NEW_SEED, OnNewSeed)
	ON_BN_CLICKED(IDC_CITY_GENERATE, OnGenerate)
	ON_BN_CLICKED(IDC_CITY_REGENERATE, OnRegenerate)
	ON_BN_CLICKED(IDC_CITY_CLEAR, OnClear)
	ON_CBN_SELCHANGE(IDC_CITY_LAYOUT, OnLayoutChanged)
	ON_CBN_SELCHANGE(IDC_CITY_ROAD, OnSettingChanged)
	ON_CBN_SELCHANGE(IDC_CITY_SIDEWALK, OnSettingChanged)
	ON_CBN_SELCHANGE(IDC_CITY_MAIN_ROAD, OnSettingChanged)
	ON_CBN_SELCHANGE(IDC_CITY_ALLEY_ROAD, OnSettingChanged)
	ON_CBN_SELCHANGE(IDC_CITY_PARKING_ROAD, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_MAIN_EVERY, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_ALLEYS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_PARKING, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_SIDEWALK_GAPS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_LANDMARKS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_WALLS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_RINGS, OnSettingChanged)
	ON_CBN_SELCHANGE(IDC_CITY_CORNER, OnSettingChanged)
	ON_BN_CLICKED(IDC_CITY_EDGE_ROAD, OnSettingChanged)
	ON_BN_CLICKED(IDC_CITY_FLATTEN, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_BLOCK_W, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_BLOCK_D, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_VARIATION, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_FILL, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_GAP, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_TRASH, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_BUSHES, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_LIGHTS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_CARS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_STREET_PROPS, OnSettingChanged)
	ON_EN_KILLFOCUS(IDC_CITY_SEED, OnSettingChanged)
END_MESSAGE_MAP()

//-------------------------------------------------------------------------------------------------
// Sets
//-------------------------------------------------------------------------------------------------

AsciiString CityOptions::getSetsFile(void)
{
	AsciiString path;
	path.format("%s%s", TheGlobalData->getPath_UserData().str(), CITY_SETS_FILE);
	return path;
}

/// Writes the sets of the tool to the file. False if it can't be written.
Bool CityOptions::writeDefaultSets(const AsciiString &path)
{
	FILE *fp = fopen(path.str(), "wb");
	if (!fp) return false;
	Bool ok = true;
	for (Int i = 0; i < (Int)NUM_DEFAULT_SETS; i++) {
		if (fputs(s_defaultSets[i], fp) < 0) ok = false;
	}
	if (fclose(fp) != 0) ok = false;
	return ok;
}

static AsciiString trimmed(const char *start, const char *end)
{
	while (start < end && (*start == ' ' || *start == '\t')) start++;
	while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) end--;
	AsciiString out;
	for (const char *p = start; p < end; p++) {
		out.concat(*p);
	}
	return out;
}

/// Cuts "a, b, c" at the commas into buf; parts past the ones written are NULL.
static void splitCommas(const AsciiString &value, char *buf, Int bufSize, char **parts, Int maxParts)
{
	strncpy(buf, value.str(), bufSize-1);
	buf[bufSize-1] = 0;
	for (Int i = 0; i < maxParts; i++) parts[i] = NULL;
	parts[0] = buf;
	Int count = 1;
	for (char *p = buf; *p && count < maxParts; p++) {
		if (*p == ',') {
			*p = 0;
			parts[count++] = p+1;
		}
	}
}

// "Name, weight, degrees"
static Bool parseItem(const AsciiString &value, CitySet *set, CityItem *item)
{
	char buf[256];
	char *parts[3];
	splitCommas(value, buf, sizeof(buf), parts, 3);
	item->name = trimmed(parts[0], parts[0] + strlen(parts[0]));
	if (item->name.isEmpty()) return false;
	item->weight = parts[1] ? atoi(parts[1]) : 1;
	if (item->weight < 1) item->weight = 1;
	item->angle = parts[2] ? (Real)atof(parts[2]) * PI / 180.0f : 0.0f;
	item->thing = TheThingFactory ? TheThingFactory->findTemplate(item->name) : NULL;
	if (item->thing == NULL) {
		if (set->missing == 0) set->firstMissing = item->name;
		set->missing++;
		return false;
	}
	return true;
}

// "Name, x, y, degrees"
static void parsePiece(const AsciiString &value, CityLandmark *landmark)
{
	char buf[256];
	char *parts[4];
	splitCommas(value, buf, sizeof(buf), parts, 4);
	AsciiString name = trimmed(parts[0], parts[0] + strlen(parts[0]));
	if (name.isEmpty()) return;
	CityPiece piece;
	piece.x = parts[1] ? (Real)atof(parts[1]) : 0.0f;
	piece.y = parts[2] ? (Real)atof(parts[2]) : 0.0f;
	piece.angle = parts[3] ? (Real)atof(parts[3]) * PI / 180.0f : 0.0f;
	piece.thing = TheThingFactory ? TheThingFactory->findTemplate(name) : NULL;
	if (piece.thing == NULL) {
		if (landmark->missing == 0) landmark->firstMissing = name;
		landmark->missing++;
		return;
	}
	landmark->pieces.push_back(piece);
}

static Bool isLandmarkSection(const char *name)
{
	return _strnicmp(name, LANDMARK_PREFIX, strlen(LANDMARK_PREFIX)) == 0;
}

void CityOptions::loadSets(void)
{
	AsciiString path = getSetsFile();
	if (GetFileAttributes(path.str()) == INVALID_FILE_ATTRIBUTES) {
		if (!writeDefaultSets(path)) {
			// The folder can't be written: the tool's own sets, from a temporary copy.
			char temp[_MAX_PATH];
			GetTempPath(sizeof(temp), temp);
			path.format("%s%s", temp, CITY_SETS_FILE);
			writeDefaultSets(path);
		}
	}
	m_sets.clear();

	static char names[16384];
	static char section[65536];
	DWORD len = GetPrivateProfileSectionNames(names, sizeof(names), path.str());

	// The landmarks first, so the sets can name them.
	std::vector<CityLandmark> landmarks;
	const char *name;
	for (name = names; name < names + len && *name; name += strlen(name) + 1) {
		if (!isLandmarkSection(name)) continue;
		CityLandmark landmark;
		landmark.name = name + strlen(LANDMARK_PREFIX);
		landmark.weight = 1;
		landmark.missing = 0;
		DWORD secLen = GetPrivateProfileSection(name, section, sizeof(section), path.str());
		for (const char *line = section; line < section + secLen && *line; line += strlen(line) + 1) {
			const char *eq = strchr(line, '=');
			if (!eq || *line == ';') continue;
			if (trimmed(line, eq).compareNoCase("Piece") == 0) {
				parsePiece(trimmed(eq + 1, eq + 1 + strlen(eq + 1)), &landmark);
			}
		}
		landmarks.push_back(landmark);
	}

	for (name = names; name < names + len && *name; name += strlen(name) + 1) {
		if (isLandmarkSection(name)) continue;
		CitySet set;
		set.name = name;
		set.buildingAngle = 0;
		set.lightAngle = 0;
		set.sidewalkOffset = -1;
		set.endCaps = false;
		set.wallLength = 0;
		set.wallAngle = 0;
		set.wallOffset = 0;
		set.missing = 0;
		DWORD secLen = GetPrivateProfileSection(name, section, sizeof(section), path.str());
		for (const char *line = section; line < section + secLen && *line; line += strlen(line) + 1) {
			const char *eq = strchr(line, '=');
			if (!eq || *line == ';') continue;
			AsciiString key = trimmed(line, eq);
			AsciiString value = trimmed(eq + 1, eq + 1 + strlen(eq + 1));
			// "Building12" is the same as "Building".
			char keyBuf[64];
			strncpy(keyBuf, key.str(), sizeof(keyBuf)-1);
			keyBuf[sizeof(keyBuf)-1] = 0;
			for (Int i = (Int)strlen(keyBuf) - 1; i > 0 && keyBuf[i] >= '0' && keyBuf[i] <= '9'; i--) {
				keyBuf[i] = 0;
			}
			CityItem item;
			std::vector<CityItem> *list = NULL;
			if (stricmp(keyBuf, "Road") == 0) {
				set.road = value;
			} else if (stricmp(keyBuf, "MainRoad") == 0) {
				set.mainRoad = value;
			} else if (stricmp(keyBuf, "AlleyRoad") == 0) {
				set.alleyRoad = value;
			} else if (stricmp(keyBuf, "ParkingRoad") == 0) {
				set.parkingRoad = value;
			} else if (stricmp(keyBuf, "Sidewalk") == 0) {
				set.sidewalk = value;
			} else if (stricmp(keyBuf, "SidewalkOffset") == 0) {
				set.sidewalkOffset = value.isEmpty() ? -1.0f : (Real)atof(value.str());
			} else if (stricmp(keyBuf, "EndCaps") == 0) {
				set.endCaps = atoi(value.str()) != 0;
			} else if (stricmp(keyBuf, "Landmark") == 0) {
				char buf[256];
				char *parts[2];
				splitCommas(value, buf, sizeof(buf), parts, 2);
				AsciiString wanted = trimmed(parts[0], parts[0] + strlen(parts[0]));
				Bool found = false;
				for (size_t k = 0; k < landmarks.size() && !found; k++) {
					if (landmarks[k].name.compareNoCase(wanted) != 0) continue;
					found = true;
					if (landmarks[k].missing > 0) {
						if (set.missing == 0) set.firstMissing = landmarks[k].firstMissing;
						set.missing += landmarks[k].missing;
					}
					if (landmarks[k].pieces.empty()) continue;
					CityLandmark landmark = landmarks[k];
					landmark.weight = parts[1] ? atoi(parts[1]) : 1;
					if (landmark.weight < 1) landmark.weight = 1;
					set.landmarks.push_back(landmark);
				}
				if (!found && !wanted.isEmpty()) {
					if (set.missing == 0) set.firstMissing = wanted;
					set.missing++;
				}
			} else if (stricmp(keyBuf, "BuildingAngle") == 0) {
				set.buildingAngle = (Real)atof(value.str()) * PI / 180.0f;
			} else if (stricmp(keyBuf, "LightAngle") == 0) {
				set.lightAngle = (Real)atof(value.str()) * PI / 180.0f;
			} else if (stricmp(keyBuf, "Building") == 0) {
				list = &set.buildings;
			} else if (stricmp(keyBuf, "Trash") == 0) {
				list = &set.trash;
			} else if (stricmp(keyBuf, "Bush") == 0) {
				list = &set.bushes;
			} else if (stricmp(keyBuf, "Light") == 0) {
				list = &set.lights;
			} else if (stricmp(keyBuf, "Car") == 0) {
				list = &set.cars;
			} else if (stricmp(keyBuf, "StreetProp") == 0) {
				list = &set.streetProps;
			} else if (stricmp(keyBuf, "Wall") == 0) {
				list = &set.walls;
			} else if (stricmp(keyBuf, "WallCorner") == 0) {
				list = &set.corners;
			} else if (stricmp(keyBuf, "WallGate") == 0) {
				list = &set.gates;
			} else if (stricmp(keyBuf, "Market") == 0) {
				list = &set.market;
			} else if (stricmp(keyBuf, "WallLength") == 0) {
				set.wallLength = (Real)atof(value.str());
			} else if (stricmp(keyBuf, "WallOffset") == 0) {
				set.wallOffset = (Real)atof(value.str());
			} else if (stricmp(keyBuf, "WallAngle") == 0) {
				set.wallAngle = (Real)atof(value.str()) * PI / 180.0f;
			}
			if (list && parseItem(value, &set, &item)) {
				list->push_back(item);
			}
		}
		// Without a length, the wall pieces are as long as the first one.
		if (set.wallLength <= 0 && !set.walls.empty()) {
			set.wallLength = set.walls[0].thing->getTemplateGeometryInfo().getMajorRadius() * 2;
		}
		if (set.wallLength < 4) set.wallLength = 30;
		m_sets.push_back(set);
	}

	CComboBox *pCombo = (CComboBox*)GetDlgItem(IDC_CITY_SET);
	if (pCombo) {
		pCombo->ResetContent();
		for (size_t i = 0; i < m_sets.size(); i++) {
			pCombo->AddString(m_sets[i].name.str());
		}
		CString wanted = ::AfxGetApp()->GetProfileString(CITY_SECTION, "Set", "Generic City");
		m_currentSet = m_sets.empty() ? -1 : 0;
		for (size_t j = 0; j < m_sets.size(); j++) {
			if (wanted.CompareNoCase(m_sets[j].name.str()) == 0) {
				m_currentSet = (Int)j;
			}
		}
		pCombo->SetCurSel(m_currentSet);
	}
	showSetInfo();
}

void CityOptions::showSetInfo(void)
{
	CString text;
	const CitySet *set = getCurrentSet();
	if (set == NULL) {
		text = "No set in CitySets.ini.";
	} else {
		text.Format("%d buildings, %d props, %d landmarks.", (Int)set->buildings.size(),
			(Int)(set->trash.size() + set->bushes.size() + set->lights.size() + set->cars.size() + set->streetProps.size()),
			(Int)set->landmarks.size());
		if (set->missing > 0) {
			CString more;
			more.Format(" %d names not found (%s).", set->missing, set->firstMissing.str());
			text += more;
		}
	}
	SetDlgItemText(IDC_CITY_SET_INFO, text);
}

const CitySet *CityOptions::getCurrentSet(void)
{
	if (m_currentSet < 0 || m_currentSet >= (Int)m_sets.size()) return NULL;
	return &m_sets[m_currentSet];
}

//-------------------------------------------------------------------------------------------------
// Panel
//-------------------------------------------------------------------------------------------------

void CityOptions::selectRoad(Int comboId, const AsciiString &name)
{
	CComboBox *pCombo = (CComboBox*)GetDlgItem(comboId);
	if (!pCombo) return;
	Int ndx = name.isEmpty() ? CB_ERR : pCombo->FindStringExact(-1, name.str());
	if (ndx == CB_ERR && comboId == IDC_CITY_SIDEWALK) ndx = pCombo->FindStringExact(-1, NO_SIDEWALK);
	if (ndx == CB_ERR && comboId == IDC_CITY_MAIN_ROAD) ndx = pCombo->FindStringExact(-1, SAME_ROAD);
	if (ndx == CB_ERR && (comboId == IDC_CITY_ALLEY_ROAD || comboId == IDC_CITY_PARKING_ROAD)) ndx = pCombo->FindStringExact(-1, NO_ROAD);
	if (ndx != CB_ERR) pCombo->SetCurSel(ndx);
}

void CityOptions::fillRoadCombos(void)
{
	CComboBox *pRoad = (CComboBox*)GetDlgItem(IDC_CITY_ROAD);
	CComboBox *pWalk = (CComboBox*)GetDlgItem(IDC_CITY_SIDEWALK);
	CComboBox *pMain = (CComboBox*)GetDlgItem(IDC_CITY_MAIN_ROAD);
	CComboBox *pAlley = (CComboBox*)GetDlgItem(IDC_CITY_ALLEY_ROAD);
	CComboBox *pPark = (CComboBox*)GetDlgItem(IDC_CITY_PARKING_ROAD);
	pRoad->ResetContent();
	pWalk->ResetContent();
	pMain->ResetContent();
	pAlley->ResetContent();
	pPark->ResetContent();
	pWalk->AddString(NO_SIDEWALK);
	pMain->AddString(SAME_ROAD);
	pAlley->AddString(NO_ROAD);
	pPark->AddString(NO_ROAD);
	if (TheTerrainRoads) {
		for (TerrainRoadType *road = TheTerrainRoads->firstRoad(); road; road = TheTerrainRoads->nextRoad(road)) {
			pRoad->AddString(road->getName().str());
			pWalk->AddString(road->getName().str());
			pMain->AddString(road->getName().str());
			pAlley->AddString(road->getName().str());
			pPark->AddString(road->getName().str());
		}
	}
	if (pRoad->GetCount() > 0) pRoad->SetCurSel(0);
	pWalk->SetCurSel(0);
	pMain->SetCurSel(0);
	pAlley->SetCurSel(0);
	pPark->SetCurSel(0);
}

static void setNumber(CWnd *pDlg, Int id, Int value)
{
	CString text;
	text.Format("%d", value);
	pDlg->SetDlgItemText(id, text);
}

static Int getNumber(CWnd *pDlg, Int id, Int minValue, Int maxValue)
{
	CString text;
	pDlg->GetDlgItemText(id, text);
	Int value = atoi(text);
	if (value < minValue) value = minValue;
	if (value > maxValue) value = maxValue;
	return value;
}

BOOL CityOptions::OnInitDialog()
{
	CDialog::OnInitDialog();
	m_staticThis = this;
	m_updating = true;

	CWinApp *app = ::AfxGetApp();
	CComboBox *pCombo = (CComboBox*)GetDlgItem(IDC_CITY_LAYOUT);
	Int layout = app->GetProfileInt(CITY_SECTION, "Layout", CITY_GRID);
	for (Int i = 0; i < NUM_LAYOUTS; i++) {
		pCombo->SetItemData(pCombo->AddString(s_layoutNames[i]), s_layouts[i]);
		if (s_layouts[i] == layout) pCombo->SetCurSel(i);
	}
	if (pCombo->GetCurSel() < 0) pCombo->SetCurSel(0);
	pCombo = (CComboBox*)GetDlgItem(IDC_CITY_CORNER);
	for (Int j = 0; j < 3; j++) pCombo->AddString(s_cornerNames[j]);
	pCombo->SetCurSel(app->GetProfileInt(CITY_SECTION, "Corner", 2));

	fillRoadCombos();
	loadSets();
	const CitySet *set = getCurrentSet();
	CString road = app->GetProfileString(CITY_SECTION, "Road", set ? set->road.str() : "");
	CString walk = app->GetProfileString(CITY_SECTION, "Sidewalk", set ? set->sidewalk.str() : "");
	CString mainRoad = app->GetProfileString(CITY_SECTION, "MainRoad", set ? set->mainRoad.str() : "");
	selectRoad(IDC_CITY_MAIN_ROAD, AsciiString((LPCSTR)mainRoad));
	CString alleyRoad = app->GetProfileString(CITY_SECTION, "AlleyRoad", set ? set->alleyRoad.str() : "");
	CString parkingRoad = app->GetProfileString(CITY_SECTION, "ParkingRoad", set ? set->parkingRoad.str() : "");
	selectRoad(IDC_CITY_ALLEY_ROAD, AsciiString((LPCSTR)alleyRoad));
	selectRoad(IDC_CITY_PARKING_ROAD, AsciiString((LPCSTR)parkingRoad));
	selectRoad(IDC_CITY_ROAD, AsciiString((LPCSTR)road));
	selectRoad(IDC_CITY_SIDEWALK, AsciiString((LPCSTR)walk));

	setNumber(this, IDC_CITY_BLOCK_W, app->GetProfileInt(CITY_SECTION, "BlockWidth", 240));
	setNumber(this, IDC_CITY_BLOCK_D, app->GetProfileInt(CITY_SECTION, "BlockDepth", 200));
	setNumber(this, IDC_CITY_VARIATION, app->GetProfileInt(CITY_SECTION, "Variation", 30));
	setNumber(this, IDC_CITY_MAIN_EVERY, app->GetProfileInt(CITY_SECTION, "MainEvery", 3));
	setNumber(this, IDC_CITY_ALLEYS, app->GetProfileInt(CITY_SECTION, "Alleys", 40));
	setNumber(this, IDC_CITY_PARKING, app->GetProfileInt(CITY_SECTION, "Parking", 10));
	setNumber(this, IDC_CITY_SIDEWALK_GAPS, app->GetProfileInt(CITY_SECTION, "SidewalkGaps", 0));
	setNumber(this, IDC_CITY_LANDMARKS, app->GetProfileInt(CITY_SECTION, "Landmarks", 50));
	setNumber(this, IDC_CITY_WALLS, app->GetProfileInt(CITY_SECTION, "Walls", 10));
	SetDlgItemText(IDC_CITY_RINGS, app->GetProfileString(CITY_SECTION, "Rings", ""));
	setNumber(this, IDC_CITY_FILL, app->GetProfileInt(CITY_SECTION, "Fill", 90));
	setNumber(this, IDC_CITY_GAP, app->GetProfileInt(CITY_SECTION, "Gap", 6));
	setNumber(this, IDC_CITY_TRASH, app->GetProfileInt(CITY_SECTION, "Trash", 30));
	setNumber(this, IDC_CITY_BUSHES, app->GetProfileInt(CITY_SECTION, "Bushes", 40));
	setNumber(this, IDC_CITY_LIGHTS, app->GetProfileInt(CITY_SECTION, "Lights", 50));
	setNumber(this, IDC_CITY_CARS, app->GetProfileInt(CITY_SECTION, "Cars", 20));
	setNumber(this, IDC_CITY_STREET_PROPS, app->GetProfileInt(CITY_SECTION, "StreetProps", 30));
	setNumber(this, IDC_CITY_SEED, app->GetProfileInt(CITY_SECTION, "Seed", 1));
	CheckDlgButton(IDC_CITY_EDGE_ROAD, app->GetProfileInt(CITY_SECTION, "EdgeRoad", 1) ? 1 : 0);
	CheckDlgButton(IDC_CITY_FLATTEN, app->GetProfileInt(CITY_SECTION, "Flatten", 0) ? 1 : 0);
	updateLayoutControls();
	setStatus("Drag a box in the 3D view, then Generate. Regenerate deletes what this tool made in the box and generates again. Clear only deletes it.");

	m_updating = false;
	return TRUE;
}

void CityOptions::saveSettings(void)
{
	CitySettings s;
	getSettings(&s);
	CWinApp *app = ::AfxGetApp();
	app->WriteProfileInt(CITY_SECTION, "Layout", s.layout);
	app->WriteProfileInt(CITY_SECTION, "Corner", s.corner);
	app->WriteProfileString(CITY_SECTION, "Road", s.road.str());
	app->WriteProfileString(CITY_SECTION, "Sidewalk", s.sidewalk.str());
	app->WriteProfileString(CITY_SECTION, "MainRoad", s.mainRoad.str());
	app->WriteProfileInt(CITY_SECTION, "MainEvery", s.mainEvery);
	app->WriteProfileString(CITY_SECTION, "AlleyRoad", s.alleyRoad.str());
	app->WriteProfileString(CITY_SECTION, "ParkingRoad", s.parkingRoad.str());
	app->WriteProfileInt(CITY_SECTION, "Alleys", s.alleys);
	app->WriteProfileInt(CITY_SECTION, "Parking", s.parking);
	app->WriteProfileInt(CITY_SECTION, "SidewalkGaps", s.sidewalkGaps);
	app->WriteProfileInt(CITY_SECTION, "Landmarks", s.landmarks);
	app->WriteProfileInt(CITY_SECTION, "Walls", s.walls);
	app->WriteProfileString(CITY_SECTION, "Rings", s.rings.str());
	app->WriteProfileInt(CITY_SECTION, "BlockWidth", (Int)s.blockWidth);
	app->WriteProfileInt(CITY_SECTION, "BlockDepth", (Int)s.blockDepth);
	app->WriteProfileInt(CITY_SECTION, "Variation", s.variation);
	app->WriteProfileInt(CITY_SECTION, "Fill", s.buildingFill);
	app->WriteProfileInt(CITY_SECTION, "Gap", (Int)s.buildingGap);
	app->WriteProfileInt(CITY_SECTION, "Trash", s.trash);
	app->WriteProfileInt(CITY_SECTION, "Bushes", s.bushes);
	app->WriteProfileInt(CITY_SECTION, "Lights", s.lights);
	app->WriteProfileInt(CITY_SECTION, "Cars", s.cars);
	app->WriteProfileInt(CITY_SECTION, "StreetProps", s.streetProps);
	app->WriteProfileInt(CITY_SECTION, "Seed", (Int)s.seed);
	app->WriteProfileInt(CITY_SECTION, "EdgeRoad", s.edgeRoad ? 1 : 0);
	app->WriteProfileInt(CITY_SECTION, "Flatten", s.flatten ? 1 : 0);
}

void CityOptions::getSettings(CitySettings *s)
{
	CityOptions *p = m_staticThis;
	if (p == NULL) return;
	CString text;
	CComboBox *pLayout = (CComboBox*)p->GetDlgItem(IDC_CITY_LAYOUT);
	s->layout = pLayout->GetCurSel() >= 0 ? (Int)pLayout->GetItemData(pLayout->GetCurSel()) : CITY_GRID;
	s->corner = ((CComboBox*)p->GetDlgItem(IDC_CITY_CORNER))->GetCurSel();
	if (s->corner < 0) s->corner = 2;
	p->GetDlgItemText(IDC_CITY_ROAD, text);
	s->road = (LPCSTR)text;
	p->GetDlgItemText(IDC_CITY_SIDEWALK, text);
	s->sidewalk = (text == NO_SIDEWALK) ? "" : (LPCSTR)text;
	p->GetDlgItemText(IDC_CITY_MAIN_ROAD, text);
	s->mainRoad = (text == SAME_ROAD) ? "" : (LPCSTR)text;
	s->mainEvery = getNumber(p, IDC_CITY_MAIN_EVERY, 0, 20);
	p->GetDlgItemText(IDC_CITY_ALLEY_ROAD, text);
	s->alleyRoad = (text == NO_ROAD) ? "" : (LPCSTR)text;
	p->GetDlgItemText(IDC_CITY_PARKING_ROAD, text);
	s->parkingRoad = (text == NO_ROAD) ? "" : (LPCSTR)text;
	s->alleys = getNumber(p, IDC_CITY_ALLEYS, 0, 100);
	s->parking = getNumber(p, IDC_CITY_PARKING, 0, 100);
	s->sidewalkGaps = getNumber(p, IDC_CITY_SIDEWALK_GAPS, 0, 100);
	s->landmarks = getNumber(p, IDC_CITY_LANDMARKS, 0, 100);
	s->walls = getNumber(p, IDC_CITY_WALLS, 0, 100);
	p->GetDlgItemText(IDC_CITY_RINGS, text);
	s->rings = (LPCSTR)text;
	s->blockWidth = (Real)getNumber(p, IDC_CITY_BLOCK_W, 60, 2000);
	s->blockDepth = (Real)getNumber(p, IDC_CITY_BLOCK_D, 60, 2000);
	s->variation = getNumber(p, IDC_CITY_VARIATION, 0, 100);
	s->buildingFill = getNumber(p, IDC_CITY_FILL, 0, 100);
	s->buildingGap = (Real)getNumber(p, IDC_CITY_GAP, 0, 200);
	s->trash = getNumber(p, IDC_CITY_TRASH, 0, 100);
	s->bushes = getNumber(p, IDC_CITY_BUSHES, 0, 100);
	s->lights = getNumber(p, IDC_CITY_LIGHTS, 0, 100);
	s->cars = getNumber(p, IDC_CITY_CARS, 0, 100);
	s->streetProps = getNumber(p, IDC_CITY_STREET_PROPS, 0, 100);
	s->seed = (UnsignedInt)getNumber(p, IDC_CITY_SEED, 0, 99999999);
	s->edgeRoad = p->IsDlgButtonChecked(IDC_CITY_EDGE_ROAD) != 0;
	s->flatten = p->IsDlgButtonChecked(IDC_CITY_FLATTEN) != 0;
}

void CityOptions::setStatus(const char *text)
{
	if (m_staticThis) m_staticThis->SetDlgItemText(IDC_CITY_STATUS, text);
}

void CityOptions::OnSetChanged()
{
	m_currentSet = ((CComboBox*)GetDlgItem(IDC_CITY_SET))->GetCurSel();
	const CitySet *set = getCurrentSet();
	if (set) {
		::AfxGetApp()->WriteProfileString(CITY_SECTION, "Set", set->name.str());
		// The set's own roads, when the game has them.
		if (!set->road.isEmpty()) selectRoad(IDC_CITY_ROAD, set->road);
		selectRoad(IDC_CITY_MAIN_ROAD, set->mainRoad);
		selectRoad(IDC_CITY_ALLEY_ROAD, set->alleyRoad);
		selectRoad(IDC_CITY_PARKING_ROAD, set->parkingRoad);
		selectRoad(IDC_CITY_SIDEWALK, set->sidewalk);
		saveSettings();
	}
	showSetInfo();
}

void CityOptions::OnEditSets()
{
	AsciiString path = getSetsFile();
	if (GetFileAttributes(path.str()) == INVALID_FILE_ATTRIBUTES) {
		writeDefaultSets(path);
	}
	ShellExecute(NULL, "open", path.str(), NULL, NULL, SW_SHOW);
}

void CityOptions::OnReloadSets()
{
	loadSets();
}

/// Puts the tool's own sets back in CitySets.ini. The old file is kept next to it.
void CityOptions::OnResetSets()
{
	AsciiString path = getSetsFile();
	AsciiString old;
	old.format("%s%s", TheGlobalData->getPath_UserData().str(), CITY_SETS_OLD_FILE);
	CString text;
	text.Format("Reset all city sets to the ones of WorldBuilder?\n\n"
		"Your changes to %s and the sets you added are replaced. The current file is kept as %s, "
		"in the same folder.", CITY_SETS_FILE, CITY_SETS_OLD_FILE);
	if (AfxMessageBox(text, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
	if (GetFileAttributes(path.str()) != INVALID_FILE_ATTRIBUTES && !CopyFile(path.str(), old.str(), FALSE)) {
		AfxMessageBox("The current file could not be copied, so nothing was reset.", MB_OK | MB_ICONERROR);
		return;
	}
	if (!writeDefaultSets(path)) {
		AfxMessageBox("The city sets file could not be written.", MB_OK | MB_ICONERROR);
	}
	loadSets();
}

void CityOptions::OnNewSeed()
{
	setNumber(this, IDC_CITY_SEED, (Int)((GetTickCount() * 2654435761u) % 99999) + 1);
	saveSettings();
}

void CityOptions::OnGenerate()
{
	saveSettings();
	CityTool::generate(false);
}

void CityOptions::OnRegenerate()
{
	saveSettings();
	CityTool::generate(true);
}

void CityOptions::OnClear()
{
	CityTool::clear();
}

void CityOptions::OnSettingChanged()
{
	if (!m_updating) saveSettings();
}

void CityOptions::OnLayoutChanged()
{
	updateLayoutControls();
	OnSettingChanged();
}

/// The Irregular and Radial blocks are not rectangles: the alleys only work in rectangles. Super
/// blocks keep them, for their square and bar blocks.
void CityOptions::updateLayoutControls(void)
{
	CComboBox *pLayout = (CComboBox*)GetDlgItem(IDC_CITY_LAYOUT);
	Int layout = pLayout->GetCurSel() >= 0 ? (Int)pLayout->GetItemData(pLayout->GetCurSel()) : CITY_GRID;
	Bool alleys = layout != CITY_IRREGULAR && layout != CITY_RADIAL;
	GetDlgItem(IDC_CITY_ALLEY_ROAD)->EnableWindow(alleys);
	GetDlgItem(IDC_CITY_ALLEYS)->EnableWindow(alleys);
	GetDlgItem(IDC_CITY_RINGS)->EnableWindow(layout == CITY_RADIAL);
}
