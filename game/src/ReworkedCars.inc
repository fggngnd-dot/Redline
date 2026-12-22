// Written by tools/cars/reworked/fit.py from fits/*.json: change those, not this.
if (d.slug == "dodgy-chargeback") { // brawler
    d.reworked = true; d.twoDoors = false;
    d.length = 5.1095f; d.width = 1.904f; d.roofHeight = 1.4578f; d.frontOverhang = 0.9421f; d.wheelbase = 3.05f; d.wheelRadius = 0.3643f;
    d.rearWheelRadius = 0.3643f; d.tyreWidth = 0.2475f; d.frontTrack = 1.579f; d.rearTrack = 1.585f; d.clearance = 0.1367f; d.bumperFront = 0.1589f;
    d.bumperRear = 0.2869f; d.beltFront = 1.0248f; d.beltRear = 1.0448f; d.noseHeight = 0.8127f; d.cowlHeight = 1.0305f; d.deckHeight = 1.1484f;
    d.tailHeight = 1.1292f; d.windshieldBase = 1.308f; d.roofFront = 2.0244f; d.roofBack = 3.7376f; d.backlightBase = 4.3657f; d.tumblehome = 0.6394f;
    d.driverHips = {0.385f, 0.4599f, -0.0924f}; d.hasRearSeat = true; d.rearSeatZ = -1.0024f;
    d.tailpipes = {glm::vec3(0.6f, 0.3349f, -2.4874f), glm::vec3(-0.6f, 0.3349f, -2.4874f)};
    d.hinges = {{"door_front", {0.9424f, 0.4999f, 1.017f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9447f, 0.4999f, -0.1159f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1408f, 1.1872f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2293f, -1.8707f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.385f, 0.8799f, 0.5876f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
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
    d.length = 5.0447f; d.width = 2.0f; d.roofHeight = 1.7759f; d.frontOverhang = 0.8588f; d.wheelbase = 3.02f; d.wheelRadius = 0.3943f;
    d.rearWheelRadius = 0.3943f; d.tyreWidth = 0.2549f; d.frontTrack = 1.661f; d.rearTrack = 1.661f; d.clearance = 0.1956f; d.bumperFront = 0.2549f;
    d.bumperRear = 0.3949f; d.beltFront = 1.1647f; d.beltRear = 1.1847f; d.noseHeight = 1.0132f; d.cowlHeight = 1.1808f; d.deckHeight = 1.6607f;
    d.tailHeight = 1.383f; d.windshieldBase = 1.1103f; d.roofFront = 1.7477f; d.roofBack = 4.7629f; d.backlightBase = 4.8919f; d.tumblehome = 0.6394f;
    d.driverHips = {0.42f, 0.7549f, 0.1235f}; d.hasRearSeat = true; d.rearSeatZ = -0.7965f;
    d.tailpipes = {glm::vec3(0.62f, 0.4399f, -2.4215f), glm::vec3(-0.62f, 0.4399f, -2.4215f)};
    d.hinges = {{"door_front", {1.0072f, 0.4999f, 1.2023f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9941f, 0.4999f, 0.0799f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.2995f, 1.3708f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.7395f, -1.9525f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.42f, 1.0249f, 0.8035f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    d.engineZ = 1.5535f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2010.0f;
}
if (d.slug == "fraud-f-1500") { // g1500
    d.reworked = true; d.twoDoors = false;
    d.length = 5.9336f; d.width = 2.024f; d.roofHeight = 1.8858f; d.frontOverhang = 0.9839f; d.wheelbase = 3.68f; d.wheelRadius = 0.4073f;
    d.rearWheelRadius = 0.4073f; d.tyreWidth = 0.2678f; d.frontTrack = 1.669f; d.rearTrack = 1.669f; d.clearance = 0.3227f; d.bumperFront = 0.4229f;
    d.bumperRear = 0.4709f; d.beltFront = 1.3318f; d.beltRear = 1.3518f; d.noseHeight = 1.0387f; d.cowlHeight = 1.3259f; d.deckHeight = 1.397f;
    d.tailHeight = 1.3872f; d.windshieldBase = 1.4249f; d.roofFront = 2.0411f; d.roofBack = 3.8389f; d.backlightBase = 3.9777f; d.tumblehome = 0.6896f;
    d.driverHips = {0.42f, 0.9249f, 0.1529f}; d.hasRearSeat = true; d.rearSeatZ = -0.7471f;
    d.tailpipes = {glm::vec3(-0.8775f, 0.452f, -2.5791f)};
    d.hinges = {{"door_front", {0.9979f, 0.4999f, 1.2722f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9888f, 0.4999f, 0.1593f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.4338f, 1.481f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.8866f, -2.9033f}, {-1.0f, -0.0f, -0.0f}, 90.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.4072f, -1.6971f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.42f, 1.1699f, 0.8329f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    d.engineZ = 1.7629f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2220.0f;
}
if (d.slug == "fraud-f-750-halt-tek-bucket") { // buckettruck
    d.reworked = true; d.twoDoors = true;
    d.length = 9.4939f; d.width = 2.5f; d.roofHeight = 2.3379f; d.frontOverhang = 1.1369f; d.wheelbase = 5.3f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3613f; d.bumperFront = 0.5415f;
    d.bumperRear = 0.4091f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.8074f; d.deckHeight = 2.6089f;
    d.tailHeight = 1.033f; d.windshieldBase = 1.7046f; d.roofFront = 3.0162f; d.roofBack = 3.3162f; d.backlightBase = 3.2002f; d.tumblehome = 0.6181f;
    d.driverHips = {0.46f, 1.4499f, 2.21f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.14f, 0.5199f, 1.14f)};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 2.8755f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 4.47f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -1.69f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 2.61f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    d.boom = {true, {0.0f, 1.5399f, -2.39f}, {0.0f, 2.5499f, -2.64f}, {-0.0f, 2.9799f, 3.11f}, {0.0f, 3.0199f, -3.09f}, {-0.57f, 2.2699f, -3.09f}, {0.0f, 1.7199f, -2.52f}, {0.0f, 2.3699f, -1.9f}, 0.1199f, {0.4104f, -0.9119f, 0.0f}, 0.482f};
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
    d.bumperRear = 0.2949f; d.beltFront = 1.0078f; d.beltRear = 1.0278f; d.noseHeight = 0.7802f; d.cowlHeight = 1.0293f; d.deckHeight = 1.0782f;
    d.tailHeight = 1.0537f; d.windshieldBase = 1.0155f; d.roofFront = 1.7064f; d.roofBack = 3.844f; d.backlightBase = 4.163f; d.tumblehome = 0.629f;
    d.driverHips = {0.365f, 0.4449f, -0.1091f}; d.hasRearSeat = true; d.rearSeatZ = -0.9091f;
    d.tailpipes = {glm::vec3(0.52f, 0.3349f, -2.0791f), glm::vec3(-0.52f, 0.3349f, -2.0791f)};
    d.hinges = {{"door_front", {0.9066f, 0.4999f, 0.9402f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9043f, 0.4999f, -0.1227f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1244f, 1.1031f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.385f, -1.3911f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.365f, 0.8649f, 0.5709f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    d.engineZ = 1.4959f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1398.0f;
}
if (d.slug == "toyoyo-calmly") { // serene
    d.reworked = true; d.twoDoors = false;
    d.length = 4.8801f; d.width = 1.836f; d.roofHeight = 1.4416f; d.frontOverhang = 0.9683f; d.wheelbase = 2.83f; d.wheelRadius = 0.3342f;
    d.rearWheelRadius = 0.3342f; d.tyreWidth = 0.2154f; d.frontTrack = 1.541f; d.rearTrack = 1.551f; d.clearance = 0.1395f; d.bumperFront = 0.1719f;
    d.bumperRear = 0.3119f; d.beltFront = 1.0285f; d.beltRear = 1.0485f; d.noseHeight = 0.7643f; d.cowlHeight = 1.0204f; d.deckHeight = 1.1263f;
    d.tailHeight = 1.1149f; d.windshieldBase = 1.1445f; d.roofFront = 1.8614f; d.roofBack = 3.5339f; d.backlightBase = 4.1419f; d.tumblehome = 0.644f;
    d.driverHips = {0.37f, 0.4749f, -0.0133f}; d.hasRearSeat = true; d.rearSeatZ = -0.8933f;
    d.tailpipes = {glm::vec3(0.56f, 0.3499f, -2.3783f), glm::vec3(-0.56f, 0.3499f, -2.3783f)};
    d.hinges = {{"door_front", {0.9232f, 0.4999f, 1.0558f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9164f, 0.4999f, -0.0369f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1213f, 1.2331f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.216f, -1.7616f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.37f, 0.8949f, 0.6667f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    d.engineZ = 1.6317f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1520.0f;
}
