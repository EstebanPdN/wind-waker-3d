// The places of the game: every stage of the disc whose data is complete, its rooms and a point to arrive at.
// Labels of at most 22 letters for the lower screen.
#define STAGES(S) \
    S("sea", "Great Sea", 0, 50, 1) \
    S("LinkRM", "Outset, Link's house", 50, 1, 1) \
    S("LinkUG", "Outset, under house", 51, 1, 0) \
    S("Omasao", "Outset, Mesa's house", 52, 1, 0) \
    S("Onobuta", "Outset, Abe and Rose", 53, 1, 0) \
    S("Ojhous", "Outset, Orca's house", 54, 2, 0) \
    S("Ojhous2", "Outset, Sturgeon", 56, 2, 0) \
    S("A_mori", "Outset, forest", 58, 1, 0) \
    S("A_umikz", "Pirate ship, deck", 59, 1, 0) \
    S("Asoko", "Pirate ship, inside", 60, 1, 1) \
    S("A_nami", "Waves (scene)", 61, 1, 0) \
    S("MajyuE", "Forsaken F., outside", 62, 1, 0) \
    S("majroom", "Forsaken F., inside", 63, 5, 1) \
    S("Mjtower", "Forsaken F., tower", 68, 1, 0) \
    S("Nitiyou", "Windfall, school", 69, 1, 0) \
    S("Kaisen", "Windfall, battle game", 70, 1, 0) \
    S("Obombh", "Windfall, bomb shop", 71, 1, 0) \
    S("Ocmera", "Windfall, picto shop", 72, 1, 0) \
    S("Opub", "Windfall, cafe bar", 73, 1, 1) \
    S("Orichh", "Windfall, rich house", 74, 1, 0) \
    S("Pdrgsh", "Windfall, jelly shop", 75, 1, 0) \
    S("Pnezumi", "Windfall, jail", 76, 1, 0) \
    S("Mukao", "Windfall, house", 77, 1, 0) \
    S("Obshop", "Beedle's ships", 78, 6, 0) \
    S("Atorizk", "Dragon Roost, aerie", 84, 1, 1) \
    S("Comori", "Dragon Roost, Komali", 85, 1, 0) \
    S("Adanmae", "Dragon Roost, pond", 86, 1, 0) \
    S("M_NewD2", "Dragon Roost Cavern", 87, 15, 1) \
    S("M_Dra09", "Dragon Roost, moblin", 102, 1, 0) \
    S("M_DragB", "Dragon Roost, Gohma", 103, 1, 1) \
    S("Omori", "Forest Haven, inside", 104, 1, 1) \
    S("Ocrogh", "Forest Haven, potions", 105, 1, 0) \
    S("Otkura", "Forest Haven, Makar", 106, 1, 0) \
    S("kindan", "Forbidden Woods", 107, 16, 1) \
    S("kinMB", "Forb. Woods, Mothula", 123, 1, 0) \
    S("kinBOSS", "Forb. Woods, K. Demos", 124, 1, 1) \
    S("Siren", "Tower of the Gods", 125, 23, 1) \
    S("SirenMB", "Tower of G., darknut", 148, 1, 0) \
    S("SirenB", "Tower of G., Gohdan", 149, 1, 1) \
    S("Hyrule", "Hyrule", 150, 1, 1) \
    S("Hyroom", "Hyrule Castle", 151, 1, 1) \
    S("kenroom", "Master Sword chamber", 152, 1, 1) \
    S("ma2room", "Forsaken F. 2, inside", 153, 5, 0) \
    S("M2tower", "Forsaken F. 2, tower", 158, 1, 0) \
    S("M2ganon", "Forsaken F. 2, Ganon", 159, 1, 0) \
    S("ma3room", "Forsaken F. 3, inside", 160, 5, 0) \
    S("Edaichi", "Earth Temple, gate", 165, 1, 0) \
    S("M_Dai", "Earth Temple", 166, 19, 1) \
    S("M_DaiMB", "Earth Temple, stalfos", 185, 1, 0) \
    S("M_DaiB", "Earth T., Jalhalla", 186, 1, 1) \
    S("Ekaze", "Wind Temple, gate", 187, 1, 0) \
    S("kaze", "Wind Temple", 188, 14, 1) \
    S("kazeMB", "Wind Temple, wizzrobe", 202, 1, 0) \
    S("kazeB", "Wind Temple, Molgera", 203, 1, 1) \
    S("GanonM", "Ganon's Tower, halls", 204, 3, 0) \
    S("GanonA", "Ganon's Tower, entry", 207, 2, 1) \
    S("GanonB", "Ganon's Tower, trials", 209, 1, 0) \
    S("GanonC", "Ganon's Tower, trials", 210, 6, 0) \
    S("GanonD", "Ganon's Tower, trials", 216, 1, 0) \
    S("GanonE", "Ganon's Tower, trials", 217, 1, 0) \
    S("Xboss0", "Trial: Gohma", 218, 1, 0) \
    S("Xboss1", "Trial: Kalle Demos", 219, 1, 0) \
    S("Xboss2", "Trial: Jalhalla", 220, 1, 0) \
    S("Xboss3", "Trial: Molgera", 221, 1, 0) \
    S("GanonJ", "Ganon's Tower, maze", 222, 12, 0) \
    S("GanonL", "Ganon's Tower, stairs", 234, 1, 0) \
    S("GanonN", "Ganon's Tower, gate", 235, 1, 0) \
    S("GanonK", "Ganon's Tower, puppet", 236, 1, 1) \
    S("GTower", "Ganon's Tower, roof", 237, 1, 1) \
    S("ADMumi", "Sea (scene)", 238, 1, 0) \
    S("Abesso", "Private cabana", 239, 1, 0) \
    S("Abship", "Submarines", 240, 8, 1) \
    S("Cave01", "Island cave 1", 248, 2, 0) \
    S("Cave02", "Island cave 2", 250, 1, 0) \
    S("Cave03", "Island cave 3", 251, 1, 0) \
    S("Cave04", "Island cave 4", 252, 1, 0) \
    S("Cave05", "Island cave 5", 253, 1, 0) \
    S("Cave06", "Island cave 6", 254, 1, 0) \
    S("Cave07", "Island cave 7", 255, 1, 0) \
    S("Cave08", "Island cave 8", 256, 3, 0) \
    S("Cave09", "Savage Labyrinth 1", 259, 16, 1) \
    S("Cave10", "Savage Labyrinth 2", 275, 16, 0) \
    S("Cave11", "Savage Labyrinth 3", 291, 16, 0) \
    S("DmSpot0", "Scene place", 307, 1, 0) \
    S("Fairy01", "Great Fairy 1", 308, 1, 1) \
    S("Fairy02", "Great Fairy 2", 309, 1, 0) \
    S("Fairy03", "Great Fairy 3", 310, 1, 0) \
    S("Fairy04", "Great Fairy 4", 311, 1, 0) \
    S("Fairy05", "Great Fairy 5", 312, 1, 0) \
    S("Fairy06", "Great Fairy 6", 313, 1, 0) \
    S("MiniHyo", "Ice Ring Isle, inside", 314, 1, 1) \
    S("MiniKaz", "Fire Mountain, inside", 315, 1, 1) \
    S("PShip", "Ghost ship 1", 316, 3, 1) \
    S("PShip2", "Ghost ship 2", 319, 1, 0) \
    S("PShip3", "Ghost ship 3", 320, 1, 0) \
    S("Pfigure", "Nintendo Gallery", 321, 1, 0) \
    S("Pjavdou", "Jabun's cavern", 322, 1, 0) \
    S("ShipD", "Islet of Steel, inside", 323, 1, 0) \
    S("SubD42", "Island cave 42", 324, 1, 0) \
    S("SubD43", "Island cave 43", 325, 1, 0) \
    S("SubD44", "Island cave 44", 326, 1, 0) \
    S("SubD45", "Island cave 45", 327, 3, 0) \
    S("SubD51", "Island cave 51", 330, 2, 0) \
    S("SubD71", "Island cave 71", 332, 3, 0) \
    S("TF_01", "Triforce cave 1", 335, 1, 0) \
    S("TF_02", "Triforce cave 2", 336, 1, 0) \
    S("TF_03", "Triforce cave 3", 337, 1, 0) \
    S("TF_04", "Triforce cave 4", 338, 1, 0) \
    S("TF_05", "Triforce cave 5", 339, 1, 0) \
    S("TF_06", "Triforce cave 6", 340, 7, 0) \
    S("TF_07", "Triforce cave 7", 347, 1, 0) \
    S("TyuTyu", "Pawprint Isle, inside", 348, 1, 0) \
    S("WarpD", "Diamond Steppe, inside", 349, 1, 0) \
    S("figureA", "Nintendo Gallery, A", 350, 1, 0) \
    S("figureB", "Nintendo Gallery, B", 351, 1, 0) \
    S("figureC", "Nintendo Gallery, C", 352, 1, 0) \
    S("figureD", "Nintendo Gallery, D", 353, 1, 0) \
    S("figureE", "Nintendo Gallery, E", 354, 1, 0) \
    S("figureF", "Nintendo Gallery, F", 355, 1, 0) \
    S("figureG", "Nintendo Gallery, G", 356, 1, 0) \
    S("kazan", "Volcano", 357, 1, 0) \
    S("sea_E", "Ending, sea", 358, 2, 0) \
    S("sea_T", "Title, sea", 360, 1, 0) \
    S("tincle", "Tingle Tower", 361, 1, 0) \
    S("Amos_T", "Test place", 362, 1, 0) \
    S("Ebesso", "Test: cabana isle", 363, 1, 0) \
    S("H_test", "Test place", 364, 1, 0) \
    S("ITest61", "Test place", 365, 2, 0) \
    S("ITest62", "Test place", 367, 1, 0) \
    S("ITest63", "Test place", 368, 1, 0) \
    S("I_SubAN", "Test place", 369, 15, 0) \
    S("I_TestM", "Test place", 384, 1, 0) \
    S("I_TestR", "Test place", 385, 1, 0) \
    S("KATA_HB", "Test place", 386, 1, 0) \
    S("KATA_RM", "Test place", 387, 32, 0) \
    S("K_Test2", "Test place", 419, 1, 0) \
    S("K_Test3", "Test place", 420, 1, 0) \
    S("K_Test4", "Test place", 421, 1, 0) \
    S("K_Test5", "Test place", 422, 1, 0) \
    S("K_Test6", "Test place", 423, 1, 0) \
    S("K_Test8", "Test place", 424, 1, 0) \
    S("K_Test9", "Test place", 425, 1, 0) \
    S("K_Testa", "Test place", 426, 1, 0) \
    S("K_Testb", "Test place", 427, 1, 0) \
    S("K_Testc", "Test place", 428, 1, 0) \
    S("K_Testd", "Test place", 429, 1, 0) \
    S("K_Teste", "Test place", 430, 1, 0) \
    S("Ocean", "Test: ocean", 431, 1, 0) \
    S("TEST", "Test place", 432, 1, 0) \
    S("VrTest", "Test place", 433, 1, 0) \
    S("morocam", "Test place", 434, 1, 0)
#define ROOMS(R) \
    R(0, 0) R(1, 0) R(2, 1) R(3, 1) R(4, 1) R(5, 100) R(6, 100) R(7, 1) R(8, 100) R(9, 99) R(10, 100) R(11, 0) R(12, 1) R(13, 0) R(14, 1) R(15, 1) R(16, 1) R(17, 0) R(18, 100) R(19, 1) R(20, 1) R(21, 100) R(22, 100) R(23, 0) R(24, 100) R(25, 100) R(26, 0) R(27, 100) R(28, 1) R(29, 5) R(30, 1) R(31, 1) R(32, 100) R(33, 1) R(34, 1) R(35, 1) R(36, 1) R(37, 100) R(38, 5) R(39, 1) R(40, 1) R(41, 1) R(42, 1) R(43, 5) R(44, 0) R(45, 1) R(46, 100) R(47, 5) R(48, 5) R(49, 100) \
    R(0, 1) \
    R(0, 1) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) \
    R(0, 0) R(1, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 2) R(2, 12) R(3, 8) R(4, 5) \
    R(0, 16) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 20) R(2, 5) R(3, 6) R(4, 7) R(6, 9) R(7, 0) R(8, 14) R(10, 0) R(11, 2) R(12, 3) R(13, 4) R(14, 5) R(15, 18) R(16, 0) \
    R(9, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 1) R(6, 0) R(7, 0) R(8, 0) R(9, 1) R(11, 0) R(12, 0) R(13, 0) R(14, 0) R(15, 0) R(16, 2) \
    R(10, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(11, 0) R(12, 0) R(13, 0) R(14, 1) R(15, 0) R(16, 0) R(17, 0) R(18, 0) R(20, 0) R(21, 0) R(22, 0) R(23, 0) \
    R(23, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 2) R(2, 12) R(3, 8) R(4, 5) \
    R(0, 16) \
    R(0, 0) \
    R(0, 0) R(1, 2) R(2, 12) R(3, 8) R(4, 5) \
    R(0, 0) \
    R(0, 0) R(1, 1) R(2, 2) R(3, 3) R(4, 5) R(5, 6) R(6, 7) R(7, 8) R(8, 10) R(9, 11) R(10, 12) R(11, 13) R(13, 14) R(14, 15) R(15, 16) R(16, 18) R(17, 19) R(18, 20) R(19, 25) \
    R(12, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 1) R(2, 2) R(3, 3) R(4, 4) R(5, 5) R(7, 7) R(8, 8) R(9, 9) R(10, 10) R(11, 11) R(12, 12) R(15, 15) R(16, 19) \
    R(6, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 1) \
    R(0, 0) R(1, 1) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(11, 0) R(13, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 100) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) \
    R(0, 0) R(1, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(1, 1) R(2, 2) R(3, 3) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(16, 0) R(17, 0) R(18, 0) R(19, 0) R(20, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(16, 0) R(17, 0) R(18, 0) R(19, 0) R(20, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(16, 0) R(17, 0) R(18, 0) R(19, 0) R(20, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) \
    R(0, 0) R(1, 0) \
    R(0, 0) R(1, 0) R(2, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 1) R(2, 2) R(3, 3) R(4, 4) R(5, 5) R(6, 6) \
    R(1, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(44, 0) \
    R(44, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(2, 0) R(3, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(11, 0) R(12, 0) R(13, 0) R(14, 0) R(15, 0) R(16, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) R(1, 0) R(2, 0) R(3, 0) R(4, 0) R(5, 0) R(6, 0) R(7, 0) R(8, 0) R(9, 0) R(10, 0) R(11, 0) R(12, 0) R(13, 0) R(14, 0) R(15, 0) R(16, 0) R(17, 0) R(18, 1) R(19, 0) R(20, 0) R(21, 0) R(22, 0) R(23, 0) R(24, 0) R(25, 0) R(26, 0) R(27, 0) R(28, 0) R(29, 0) R(30, 0) R(31, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0) \
    R(0, 0)
#define ISLANDS(I) \
    I("Forsaken Fortress") \
    I("Star Island") \
    I("Northern Fairy Island") \
    I("Gale Isle") \
    I("Crescent Moon Island") \
    I("Seven-Star Isles") \
    I("Overlook Island") \
    I("Four-Eye Reef") \
    I("Mother and Child Isles") \
    I("Spectacle Island") \
    I("Windfall Island") \
    I("Pawprint Isle") \
    I("Dragon Roost Island") \
    I("Flight Control Platform") \
    I("Western Fairy Island") \
    I("Rock Spire Isle") \
    I("Tingle Island") \
    I("N. Triangle Island") \
    I("Eastern Fairy Island") \
    I("Fire Mountain") \
    I("Star Belt Archipelago") \
    I("Three-Eye Reef") \
    I("Greatfish Isle") \
    I("Cyclops Reef") \
    I("Six-Eye Reef") \
    I("Tower of the Gods") \
    I("E. Triangle Island") \
    I("Thorned Fairy Island") \
    I("Needle Rock Isle") \
    I("Islet of Steel") \
    I("Stone Watcher Island") \
    I("S. Triangle Island") \
    I("Private Oasis") \
    I("Bomb Island") \
    I("Bird's Peak Rock") \
    I("Diamond Steppe Island") \
    I("Five-Eye Reef") \
    I("Shark Island") \
    I("Southern Fairy Island") \
    I("Ice Ring Isle") \
    I("Forest Haven") \
    I("Cliff Plateau Isles") \
    I("Horseshoe Island") \
    I("Outset Island") \
    I("Headstone Island") \
    I("Two-Eye Reef") \
    I("Angular Isles") \
    I("Boating Course") \
    I("Five-Star Isles")
