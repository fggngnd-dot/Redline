// Written by tools/cars/reworked/fit.py from fits/*.json: change those, not this.
if (d.slug == "bmv-5-serious") { // r5
    d.reworked = true; d.twoDoors = false;
    d.length = 4.963f; d.width = 1.868f; d.roofHeight = 1.4704f; d.frontOverhang = 0.874f; d.wheelbase = 2.98f; d.wheelRadius = 0.3389f;
    d.rearWheelRadius = 0.3389f; d.tyreWidth = 0.245f; d.frontTrack = 1.549f; d.rearTrack = 1.553f; d.clearance = 0.1445f; d.bumperFront = 0.1719f;
    d.bumperRear = 0.2839f; d.beltFront = 1.0294f; d.beltRear = 1.0494f; d.noseHeight = 0.8221f; d.cowlHeight = 1.0415f; d.deckHeight = 1.1616f;
    d.tailHeight = 1.1204f; d.windshieldBase = 1.3049f; d.roofFront = 2.0216f; d.roofBack = 3.6146f; d.backlightBase = 4.2625f; d.tumblehome = 0.6292f;
    d.driverHips = {0.392f, 0.4649f, -0.0925f}; d.hasRearSeat = true; d.rearSeatZ = -0.9725f;
    d.tailpipes = {glm::vec3(0.6f, 0.3299f, -2.4215f), glm::vec3(-0.6f, 0.3299f, -2.4215f)};
    d.hinges = {{"door_front", {0.9272f, 0.4999f, 0.9916f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9323f, 0.4999f, -0.1211f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1467f, 1.1213f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2343f, -1.8207f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.392f, 0.8849f, 0.5875f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.078f, 0.137f, 0.247f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4175f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1705.0f;
}
if (d.slug == "dodgy-chargeback-pursuit") { // pursuit
    d.reworked = true; d.twoDoors = false;
    d.length = 5.2314f; d.width = 1.904f; d.roofHeight = 1.4578f; d.frontOverhang = 1.064f; d.wheelbase = 3.05f; d.wheelRadius = 0.3634f;
    d.rearWheelRadius = 0.3634f; d.tyreWidth = 0.245f; d.frontTrack = 1.579f; d.rearTrack = 1.585f; d.clearance = 0.1364f; d.bumperFront = 0.29f;
    d.bumperRear = 0.2869f; d.beltFront = 1.0247f; d.beltRear = 1.0447f; d.noseHeight = 0.7798f; d.cowlHeight = 1.0297f; d.deckHeight = 1.1463f;
    d.tailHeight = 1.1292f; d.windshieldBase = 1.4299f; d.roofFront = 3.2164f; d.roofBack = 3.5164f; d.backlightBase = 4.4876f; d.tumblehome = 0.6405f;
    d.driverHips = {0.385f, 0.4599f, -0.1533f}; d.hasRearSeat = true; d.rearSeatZ = -1.0633f;
    d.tailpipes = {glm::vec3(0.6f, 0.3349f, -2.5483f), glm::vec3(-0.6f, 0.3349f, -2.5483f)};
    d.hinges = {{"door_front", {0.9424f, 0.4999f, 0.9559f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9449f, 0.4999f, -0.1769f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1406f, 1.1266f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2283f, -1.9316f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.385f, 0.8799f, 0.5267f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.027f, 0.031f, 0.039f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4217f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 2065.0f;
}
if (d.slug == "dodgy-chargeback") { // brawler
    d.reworked = true; d.twoDoors = false;
    d.length = 5.1095f; d.width = 1.904f; d.roofHeight = 1.4578f; d.frontOverhang = 0.9421f; d.wheelbase = 3.05f; d.wheelRadius = 0.3643f;
    d.rearWheelRadius = 0.3643f; d.tyreWidth = 0.2475f; d.frontTrack = 1.579f; d.rearTrack = 1.585f; d.clearance = 0.1364f; d.bumperFront = 0.1589f;
    d.bumperRear = 0.2869f; d.beltFront = 1.0247f; d.beltRear = 1.0447f; d.noseHeight = 0.8127f; d.cowlHeight = 1.0297f; d.deckHeight = 1.1463f;
    d.tailHeight = 1.1292f; d.windshieldBase = 1.308f; d.roofFront = 2.0244f; d.roofBack = 3.7376f; d.backlightBase = 4.3657f; d.tumblehome = 0.6401f;
    d.driverHips = {0.385f, 0.4599f, -0.0924f}; d.hasRearSeat = true; d.rearSeatZ = -1.0024f;
    d.tailpipes = {glm::vec3(0.6f, 0.3349f, -2.4874f), glm::vec3(-0.6f, 0.3349f, -2.4874f)};
    d.hinges = {{"door_front", {0.9424f, 0.4999f, 1.0169f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9449f, 0.4999f, -0.1159f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1406f, 1.1876f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2283f, -1.8707f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.385f, 0.8799f, 0.5876f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.698f, 0.22f, 0.059f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4826f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1935.0f;
}
if (d.slug == "fontainebleh-revoltin-48-flatbed") { // tollgate_plank_48
    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)
    d.length = 14.7601f; d.width = 2.604f; d.frontOverhang = 0.8655f; d.wheelbase = 3.073f; d.wheelRadius = 0.5075f; d.tyreWidth = 0.283f; d.rimRadius = 0.286f;
    d.frontTrack = d.rearTrack = 1.816f; d.fifthWheelZ = 6.5145f; d.couplingHeight = 1.252f; d.landingShoe = {0.62f, 0.322f, 3.7115f};
    d.physics.centerOfMassForward += d.physics.axleCenter - -4.92f; d.physics.axleCenter = -4.92f; // the load stays where it was
    d.physics.mass = 4990.0f + d.cargoMass; d.physics.suspensionTravel = 0.17f;
    d.hinges = {{"part_landing_legs", {0.62f, 0.322f, 3.7115f}, {0.0f, -1.0f, -0.0f}, 0.0f, 0.31f}, {"part_landing_crank", {0.765f, 0.822f, 3.7115f}, {1.0f, 0.0f, -0.0f}, 5040.0f, 0.0f}, {"part_axle_front", {0.0f, 0.612f, -2.8835f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}, {"part_axle_rear", {0.0f, 0.612f, -5.9565f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}};
}
if (d.slug == "fraud-exploiter") { // trailmaster
    d.reworked = true; d.twoDoors = false;
    d.length = 5.0526f; d.width = 2.0f; d.roofHeight = 1.7759f; d.frontOverhang = 0.8667f; d.wheelbase = 3.02f; d.wheelRadius = 0.3943f;
    d.rearWheelRadius = 0.3943f; d.tyreWidth = 0.2549f; d.frontTrack = 1.661f; d.rearTrack = 1.661f; d.clearance = 0.1956f; d.bumperFront = 0.2549f;
    d.bumperRear = 0.3949f; d.beltFront = 1.1647f; d.beltRear = 1.1847f; d.noseHeight = 1.0132f; d.cowlHeight = 1.1808f; d.deckHeight = 1.6607f;
    d.tailHeight = 1.383f; d.windshieldBase = 1.1182f; d.roofFront = 1.7556f; d.roofBack = 4.7708f; d.backlightBase = 4.8998f; d.tumblehome = 0.6381f;
    d.driverHips = {0.42f, 0.7549f, 0.1196f}; d.hasRearSeat = true; d.rearSeatZ = -0.8004f;
    d.tailpipes = {glm::vec3(0.62f, 0.4399f, -2.4254f), glm::vec3(-0.62f, 0.4399f, -2.4254f)};
    d.hinges = {{"door_front", {1.0072f, 0.4999f, 1.1983f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9942f, 0.4999f, 0.076f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.299f, 1.3674f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.7387f, -1.9605f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.42f, 1.0249f, 0.7996f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.114f, 0.231f, 0.208f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5496f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2010.0f;
}
if (d.slug == "fraud-f-1500") { // g1500
    d.reworked = true; d.twoDoors = false;
    d.length = 5.9326f; d.width = 2.024f; d.roofHeight = 1.8858f; d.frontOverhang = 0.9838f; d.wheelbase = 3.68f; d.wheelRadius = 0.4073f;
    d.rearWheelRadius = 0.4073f; d.tyreWidth = 0.2678f; d.frontTrack = 1.669f; d.rearTrack = 1.669f; d.clearance = 0.323f; d.bumperFront = 0.4229f;
    d.bumperRear = 0.4727f; d.beltFront = 1.3317f; d.beltRear = 1.3517f; d.noseHeight = 1.0387f; d.cowlHeight = 1.3259f; d.deckHeight = 1.397f;
    d.tailHeight = 1.3872f; d.windshieldBase = 1.4249f; d.roofFront = 2.0411f; d.roofBack = 3.8388f; d.backlightBase = 3.9776f; d.tumblehome = 0.6897f;
    d.driverHips = {0.42f, 0.9249f, 0.1525f}; d.hasRearSeat = true; d.rearSeatZ = -0.6925f;
    d.tailpipes = {glm::vec3(-0.8775f, 0.452f, -2.5796f)};
    d.hinges = {{"door_front", {0.9979f, 0.4999f, 1.2716f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9888f, 0.4999f, 0.1589f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.4337f, 1.4805f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9223f, -2.9038f}, {-1.0f, -0.0f, -0.0f}, 90.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.4072f, -1.6975f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.42f, 1.1699f, 0.8325f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.2f, 0.282f, 0.373f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.7625f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2220.0f;
}
if (d.slug == "fraud-f-650-rollback") { // rollback
    d.reworked = true; d.twoDoors = true;
    d.length = 8.9358f; d.width = 2.506f; d.roofHeight = 2.3379f; d.frontOverhang = 1.1358f; d.wheelbase = 5.2f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3606f; d.bumperFront = 0.5399f;
    d.bumperRear = 0.5349f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.7742f; d.deckHeight = 1.1999f;
    d.tailHeight = 1.1999f; d.windshieldBase = 1.7035f; d.roofFront = 3.0748f; d.roofBack = 3.3748f; d.backlightBase = 3.1991f; d.tumblehome = 0.6153f;
    d.driverHips = {0.46f, 1.4499f, 1.9321f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.14f, 0.5199f, 0.8621f)};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 2.5975f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 4.1921f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -1.8679f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5088f, 3.3321f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_bed_tilt", {0.0f, 0.9899f, -3.6179f}, {-1.0f, 0.0f, 0.0f}, 16.0f, 0.0f}, {"part_bed_slide", {0.0f, 1.1999f, -3.6179f}, {0.0f, 0.0f, -1.0f}, 0.0f, 3.05f}, {"part_bed_ram", {0.4935f, 0.7199f, -0.7679f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.0f}, {"part_bed_rod", {0.4935f, 1.0244f, 0.3021f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 2.3321f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.702f, 0.071f, 0.114f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 3.3521f;
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 38.0f;
    d.physics.mass = 8600.0f;
}
if (d.slug == "fraud-f-750-halt-tek-bucket") { // buckettruck
    d.reworked = true; d.twoDoors = true;
    d.length = 9.4939f; d.width = 2.5f; d.roofHeight = 2.3379f; d.frontOverhang = 1.1369f; d.wheelbase = 5.3f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3613f; d.bumperFront = 0.5403f;
    d.bumperRear = 0.4091f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.7742f; d.deckHeight = 2.6089f;
    d.tailHeight = 1.033f; d.windshieldBase = 1.7046f; d.roofFront = 3.0162f; d.roofBack = 3.3162f; d.backlightBase = 3.2002f; d.tumblehome = 0.6181f;
    d.driverHips = {0.46f, 1.4499f, 2.21f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.14f, 0.5199f, 1.14f)};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 2.8755f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 4.47f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -1.69f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5088f, 3.61f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 2.61f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    d.boom = {true, {0.0f, 1.5399f, -2.39f}, {0.0f, 2.5499f, -2.64f}, {-0.0f, 2.9799f, 3.11f}, {0.0f, 3.0199f, -3.09f}, {-0.57f, 2.2699f, -3.09f}, {0.0f, 1.7199f, -2.52f}, {0.0f, 2.3699f, -1.9f}, 0.1199f, {0.4104f, -0.9119f, 0.0f}, 0.482f};
    if (d.paints.size() == 1) d.paints = {{0.933f, 0.941f, 0.933f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 3.63f;
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 38.0f;
    d.physics.mass = 11800.0f;
}
if (d.slug == "great-drain-everlast-53-dry-van") { // tollgate_longbox_53
    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)
    d.length = 16.3593f; d.width = 2.6265f; d.frontOverhang = 1.0705f; d.wheelbase = 1.245f; d.wheelRadius = 0.5075f; d.tyreWidth = 0.283f; d.rimRadius = 0.286f;
    d.frontTrack = d.rearTrack = 1.816f; d.fifthWheelZ = 7.1092f; d.couplingHeight = 1.252f; d.landingShoe = {0.62f, 0.322f, 4.3912f};
    d.physics.centerOfMassForward += d.physics.axleCenter - -6.2763f; d.physics.axleCenter = -6.2763f; // the load stays where it was
    d.physics.mass = 6350.0f + d.cargoMass; d.physics.suspensionTravel = 0.17f;
    d.hinges = {{"part_landing_legs", {0.62f, 0.322f, 4.3912f}, {0.0f, -1.0f, -0.0f}, 0.0f, 0.31f}, {"part_landing_crank", {0.765f, 1.07f, 4.3912f}, {1.0f, 0.0f, -0.0f}, 5040.0f, 0.0f}, {"part_axle_front", {0.0f, 0.612f, -5.1538f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}, {"part_axle_rear", {0.0f, 0.612f, -6.3988f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}};
}
if (d.slug == "heil-mary-petrolia-9200-tanker") { // tollgate_vessel_9000
    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)
    d.length = 12.7266f; d.width = 2.5318f; d.frontOverhang = 0.8936f; d.wheelbase = 1.245f; d.wheelRadius = 0.5075f; d.tyreWidth = 0.283f; d.rimRadius = 0.286f;
    d.frontTrack = d.rearTrack = 1.816f; d.fifthWheelZ = 5.4697f; d.couplingHeight = 1.252f; d.landingShoe = {0.6f, 0.322f, 2.7697f};
    d.physics.centerOfMassForward += d.physics.axleCenter - -4.5928f; d.physics.axleCenter = -4.5928f; // the load stays where it was
    d.physics.mass = 4900.0f + d.cargoMass; d.physics.suspensionTravel = 0.17f;
    d.hinges = {{"part_landing_legs", {0.6f, 0.322f, 2.7697f}, {0.0f, -1.0f, -0.0f}, 0.0f, 0.31f}, {"part_landing_crank", {0.745f, 1.068f, 2.7697f}, {1.0f, 0.0f, -0.0f}, 5040.0f, 0.0f}, {"part_axle_front", {0.0f, 0.612f, -3.4703f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}, {"part_axle_rear", {0.0f, 0.612f, -4.7153f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}};
}
if (d.slug == "hondont-civic-duty") { // pace
    d.reworked = true; d.twoDoors = false;
    d.length = 4.3808f; d.width = 1.8f; d.roofHeight = 1.4301f; d.frontOverhang = 0.8395f; d.wheelbase = 2.7f; d.wheelRadius = 0.3254f;
    d.rearWheelRadius = 0.3254f; d.tyreWidth = 0.2172f; d.frontTrack = 1.509f; d.rearTrack = 1.515f; d.clearance = 0.1397f; d.bumperFront = 0.1699f;
    d.bumperRear = 0.2949f; d.beltFront = 1.0084f; d.beltRear = 1.0284f; d.noseHeight = 0.7802f; d.cowlHeight = 1.0304f; d.deckHeight = 1.0782f;
    d.tailHeight = 1.0537f; d.windshieldBase = 1.0155f; d.roofFront = 1.7064f; d.roofBack = 3.844f; d.backlightBase = 4.163f; d.tumblehome = 0.6288f;
    d.driverHips = {0.365f, 0.4449f, -0.1091f}; d.hasRearSeat = true; d.rearSeatZ = -0.9091f;
    d.tailpipes = {glm::vec3(0.52f, 0.3349f, -2.0791f), glm::vec3(-0.52f, 0.3349f, -2.0791f)};
    d.hinges = {{"door_front", {0.9066f, 0.4999f, 0.9402f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9043f, 0.4999f, -0.1226f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1234f, 1.1031f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.3852f, -1.3858f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.365f, 0.8649f, 0.5709f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.541f, 0.078f, 0.125f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4959f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1398.0f;
}
if (d.slug == "lambo-not-revulto") { // fulmine
    d.reworked = true; d.twoDoors = true;
    d.length = 4.9443f; d.width = 2.024f; d.roofHeight = 1.1652f; d.frontOverhang = 1.0857f; d.wheelbase = 2.78f; d.wheelRadius = 0.3306f;
    d.rearWheelRadius = 0.3545f; d.tyreWidth = 0.2576f; d.frontTrack = 1.613f; d.rearTrack = 1.567f; d.clearance = 0.0909f; d.bumperFront = 0.1159f;
    d.bumperRear = 0.2452f; d.beltFront = 0.8325f; d.beltRear = 0.8525f; d.noseHeight = 0.4643f; d.cowlHeight = 0.8462f; d.deckHeight = 1.0374f;
    d.tailHeight = 0.9456f; d.windshieldBase = 1.3067f; d.roofFront = 2.0964f; d.roofBack = 3.0464f; d.backlightBase = 3.4645f; d.tumblehome = 0.5899f;
    d.driverHips = {0.385f, 0.2049f, -0.0335f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.115f, 0.3849f, -2.4435f), glm::vec3(-0.115f, 0.3849f, -2.4435f)};
    d.hinges = {{"door_front", {0.8671f, 0.8099f, 0.9464f}, {0.922f, -0.3872f, 0.0f}, 72.0f, 0.0f}, {"hood", {-0.0f, 0.8995f, 1.1305f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.104f, -1.0701f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"steering", {0.385f, 0.6249f, 0.6465f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.784f, 0.831f, 0.0f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.112f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1575.0f;
}
if (d.slug == "porch-912-carrion") { // kestrel
    d.reworked = true; d.twoDoors = true;
    d.length = 4.5304f; d.width = 1.816f; d.roofHeight = 1.3053f; d.frontOverhang = 0.9329f; d.wheelbase = 2.45f; d.wheelRadius = 0.3353f;
    d.rearWheelRadius = 0.3573f; d.tyreWidth = 0.2374f; d.frontTrack = 1.493f; d.rearTrack = 1.493f; d.clearance = 0.1105f; d.bumperFront = 0.1319f;
    d.bumperRear = 0.2455f; d.beltFront = 0.9441f; d.beltRear = 0.9641f; d.noseHeight = 0.6334f; d.cowlHeight = 0.9129f; d.deckHeight = 1.0386f;
    d.tailHeight = 0.8419f; d.windshieldBase = 1.2039f; d.roofFront = 1.9234f; d.roofBack = 2.9286f; d.backlightBase = 3.6465f; d.tumblehome = 0.5756f;
    d.driverHips = {0.385f, 0.3379f, -0.1177f}; d.hasRearSeat = true; d.rearSeatZ = -0.7377f;
    d.tailpipes = {glm::vec3(0.485f, 0.2999f, -2.1377f), glm::vec3(-0.485f, 0.2999f, -2.1377f)};
    d.hinges = {{"door_front", {0.8944f, 0.4999f, 0.821f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.0132f, 1.0425f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.0669f, -1.4796f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"steering", {0.385f, 0.7579f, 0.5623f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.122f, 0.353f, 0.29f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.124f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1515.0f;
}
if (d.slug == "tezla-model-ex") { // arc
    d.reworked = true; d.twoDoors = false;
    d.length = 4.7147f; d.width = 1.852f; d.roofHeight = 1.4398f; d.frontOverhang = 0.8348f; d.wheelbase = 2.88f; d.wheelRadius = 0.3344f;
    d.rearWheelRadius = 0.3344f; d.tyreWidth = 0.2351f; d.frontTrack = 1.543f; d.rearTrack = 1.547f; d.clearance = 0.1359f; d.bumperFront = 0.1699f;
    d.bumperRear = 0.3049f; d.beltFront = 1.0208f; d.beltRear = 1.0408f; d.noseHeight = 0.7881f; d.cowlHeight = 1.0249f; d.deckHeight = 1.1456f;
    d.tailHeight = 1.1163f; d.windshieldBase = 1.1656f; d.roofFront = 1.8924f; d.roofBack = 3.4754f; d.backlightBase = 4.1033f; d.tumblehome = 0.6342f;
    d.driverHips = {0.375f, 0.4899f, -0.0974f}; d.hasRearSeat = true; d.rearSeatZ = -0.9724f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {0.9178f, 0.4999f, 0.9867f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9226f, 0.4999f, -0.126f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1279f, 1.1355f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2236f, -1.7804f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.375f, 0.8879f, 0.5826f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.875f, 0.894f, 0.91f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.3526f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1844.0f;
}
if (d.slug == "toyoyo-calmly") { // serene
    d.reworked = true; d.twoDoors = false;
    d.length = 4.8809f; d.width = 1.836f; d.roofHeight = 1.4416f; d.frontOverhang = 0.9692f; d.wheelbase = 2.83f; d.wheelRadius = 0.3342f;
    d.rearWheelRadius = 0.3342f; d.tyreWidth = 0.2154f; d.frontTrack = 1.541f; d.rearTrack = 1.551f; d.clearance = 0.1395f; d.bumperFront = 0.1719f;
    d.bumperRear = 0.3119f; d.beltFront = 1.0285f; d.beltRear = 1.0485f; d.noseHeight = 0.7643f; d.cowlHeight = 1.0238f; d.deckHeight = 1.1263f;
    d.tailHeight = 1.1149f; d.windshieldBase = 1.1453f; d.roofFront = 1.8622f; d.roofBack = 3.5347f; d.backlightBase = 4.1427f; d.tumblehome = 0.6434f;
    d.driverHips = {0.37f, 0.4749f, -0.0137f}; d.hasRearSeat = true; d.rearSeatZ = -0.8937f;
    d.tailpipes = {glm::vec3(0.56f, 0.3499f, -2.3787f), glm::vec3(-0.56f, 0.3499f, -2.3787f)};
    d.hinges = {{"door_front", {0.9232f, 0.4999f, 1.0555f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9164f, 0.4999f, -0.0373f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.122f, 1.2327f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2159f, -1.762f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.37f, 0.8949f, 0.6663f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.435f, 0.522f, 0.584f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.6313f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1520.0f;
}
