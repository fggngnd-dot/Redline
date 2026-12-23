// Written by tools/cars/reworked/fit.py from fits/*.json: change those, not this.
if (d.slug == "am-general-ly-hum-drum-troop-carrier") { // ardent_troop_carrier
    d.reworked = true; d.twoDoors = false;
    d.length = 4.971f; d.width = 2.2238f; d.roofHeight = 1.919f; d.frontOverhang = 0.8618f; d.wheelbase = 3.3f; d.wheelRadius = 0.4699f;
    d.rearWheelRadius = 0.4699f; d.tyreWidth = 0.3227f; d.rearTyreWidth = 0.3227f; d.frontTrack = 1.82f; d.rearTrack = 1.82f; d.clearance = 0.4324f;
    d.bumperFront = 0.5109f; d.bumperRear = 0.5119f; d.beltFront = 1.3921f; d.beltRear = 1.4121f; d.noseHeight = 0.9934f; d.cowlHeight = 1.6114f;
    d.deckHeight = 1.9395f; d.tailHeight = 1.8389f; d.windshieldBase = 1.8264f; d.roofFront = 2.0034f; d.roofBack = 2.5609f; d.backlightBase = 2.9109f;
    d.tumblehome = 0.9f;
    d.driverHips = {0.765f, 0.8619f, 0.0238f}; d.hasRearSeat = true; d.rearSeatZ = -0.6762f;
    d.tailpipes = {glm::vec3(-0.6263f, 0.6065f, -2.3957f)};
    d.hinges = {{"door_front", {1.101f, 1.2094f, 0.6087f}, {0.0f, -1.0f, -0.0f}, 70.0f, 0.0f}, {"door_rear", {1.101f, 1.2094f, -0.1912f}, {0.0f, -1.0f, -0.0f}, 70.0f, 0.0f}, {"hood", {0.0f, 0.7719f, 2.3238f}, {1.0f, 0.0f, -0.0f}, 62.0f, 0.0f}, {"steering", {0.765f, 1.2269f, 0.4588f}, {0.0f, 0.6f, -0.8f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.294f, 0.318f, 0.216f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 28.0f;
    d.physics.mass = 2850.0f;
}
if (d.slug == "ashcombe-apex-gt3-r") { // apex
    d.reworked = true; d.twoDoors = true;
    d.length = 4.6421f; d.width = 2.1713f; d.roofHeight = 1.2398f; d.frontOverhang = 1.0531f; d.wheelbase = 2.7f; d.wheelRadius = 0.3526f;
    d.rearWheelRadius = 0.3566f; d.tyreWidth = 0.309f; d.rearTyreWidth = 0.3189f; d.frontTrack = 1.6226f; d.rearTrack = 1.68f; d.clearance = 0.08f;
    d.bumperFront = 0.069f; d.bumperRear = 0.3425f; d.beltFront = 0.9325f; d.beltRear = 0.9525f; d.noseHeight = 0.5637f; d.cowlHeight = 0.9262f;
    d.deckHeight = 0.974f; d.tailHeight = 1.269f; d.windshieldBase = 1.5839f; d.roofFront = 2.2962f; d.roofBack = 3.3135f; d.backlightBase = 3.9718f;
    d.tumblehome = 0.5872f;
    d.driverHips = {0.378f, 0.34f, -0.342f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.0f, 0.4f, -2.262f)};
    d.hinges = {{"door_front", {0.9586f, 0.5f, 0.6449f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.881f, 0.7353f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9558f, -1.717f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.378f, 0.7f, 0.118f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.91f, 0.918f, 0.925f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 0.998f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "ashcombe-vesper-gt8") { // vesper
    d.reworked = true; d.twoDoors = true;
    d.length = 4.4999f; d.width = 2.0115f; d.roofHeight = 1.2747f; d.frontOverhang = 0.9122f; d.wheelbase = 2.705f; d.wheelRadius = 0.363f;
    d.rearWheelRadius = 0.364f; d.tyreWidth = 0.2778f; d.rearTyreWidth = 0.3282f; d.frontTrack = 1.4542f; d.rearTrack = 1.6146f; d.clearance = 0.0868f;
    d.bumperFront = 0.1079f; d.bumperRear = 0.308f; d.beltFront = 0.9472f; d.beltRear = 0.9672f; d.noseHeight = 0.6575f; d.cowlHeight = 0.9701f;
    d.deckHeight = 1.0097f; d.tailHeight = 0.9368f; d.windshieldBase = 1.5357f; d.roofFront = 2.1493f; d.roofBack = 3.169f; d.backlightBase = 3.8933f;
    d.tumblehome = 0.6295f;
    d.driverHips = {0.365f, 0.4599f, -0.4348f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.56f, 0.3949f, -2.1948f), glm::vec3(-0.56f, 0.3949f, -2.1948f), glm::vec3(0.44f, 0.3949f, -2.1948f), glm::vec3(-0.44f, 0.3949f, -2.1948f)};
    d.hinges = {{"door_front", {0.9398f, 0.4999f, 0.7273f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9196f, 0.755f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9972f, -1.6051f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.365f, 0.7999f, 0.1552f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.541f, 0.059f, 0.11f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.1052f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "autoscar-xpeditious-packer") { // packer
    d.reworked = true; d.twoDoors = true;
    d.length = 10.1838f; d.width = 2.5827f; d.roofHeight = 3.5029f; d.frontOverhang = 1.1358f; d.wheelbase = 5.4f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3606f;
    d.bumperFront = 0.5399f; d.bumperRear = 0.5349f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.387f; d.cowlHeight = 1.7742f;
    d.deckHeight = 1.0235f; d.tailHeight = 1.0449f; d.windshieldBase = 1.7039f; d.roofFront = 2.139f; d.roofBack = 9.8281f; d.backlightBase = 9.8781f;
    d.tumblehome = 0.8625f;
    d.driverHips = {0.46f, 1.4499f, 2.5561f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.14f, 0.5199f, 1.4861f)};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 3.2215f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 4.8161f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -1.4439f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5088f, 3.9561f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 2.9561f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.122f, 0.353f, 0.204f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 3.9761f;
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 38.0f;
    d.physics.mass = 14900.0f;
}
if (d.slug == "blue-bored-vision-school-bus") { // schoolbus
    d.reworked = true; d.twoDoors = true;
    d.length = 11.7261f; d.width = 2.424f; d.roofHeight = 3.1044f; d.frontOverhang = 1.1228f; d.wheelbase = 6.1f; d.wheelRadius = 0.4897f;
    d.rearWheelRadius = 0.4897f; d.tyreWidth = 0.2504f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.035f; d.rearTrack = 2.06f; d.clearance = 0.1952f;
    d.bumperFront = 0.5197f; d.bumperRear = 0.4028f; d.beltFront = 0.6486f; d.beltRear = 0.6686f; d.noseHeight = 1.1513f; d.cowlHeight = 1.6721f;
    d.deckHeight = 2.8864f; d.tailHeight = 2.7156f; d.windshieldBase = 1.4545f; d.roofFront = 1.6396f; d.roofBack = 10.7314f; d.backlightBase = 11.5676f;
    d.tumblehome = 0.9276f;
    d.driverHips = {0.5f, 1.5897f, 3.5402f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"hood", {-0.0f, 1.1876f, 5.6175f}, {1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.4895f, -1.3598f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.4895f, 4.7402f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.5f, 1.7597f, 3.9802f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.961f, 0.639f, 0.0f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 5.0202f;
    d.physics.suspensionTravel = 0.12f;
    d.physics.maxSteerDegrees = 45.0f;
    d.physics.mass = 9500.0f;
}
if (d.slug == "bmv-5-serious") { // r5
    d.reworked = true; d.twoDoors = false;
    d.length = 4.963f; d.width = 1.868f; d.roofHeight = 1.4704f; d.frontOverhang = 0.874f; d.wheelbase = 2.98f; d.wheelRadius = 0.3389f;
    d.rearWheelRadius = 0.3389f; d.tyreWidth = 0.245f; d.rearTyreWidth = 0.245f; d.frontTrack = 1.549f; d.rearTrack = 1.553f; d.clearance = 0.1445f;
    d.bumperFront = 0.1719f; d.bumperRear = 0.2839f; d.beltFront = 1.0294f; d.beltRear = 1.0494f; d.noseHeight = 0.8221f; d.cowlHeight = 1.0415f;
    d.deckHeight = 1.1616f; d.tailHeight = 1.1204f; d.windshieldBase = 1.3049f; d.roofFront = 2.0216f; d.roofBack = 3.6146f; d.backlightBase = 4.2625f;
    d.tumblehome = 0.6292f;
    d.driverHips = {0.392f, 0.4649f, -0.0925f}; d.hasRearSeat = true; d.rearSeatZ = -0.9725f;
    d.tailpipes = {glm::vec3(0.6f, 0.3299f, -2.4215f), glm::vec3(-0.6f, 0.3299f, -2.4215f)};
    d.hinges = {{"door_front", {0.9272f, 0.4999f, 0.9916f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9323f, 0.4999f, -0.1211f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1467f, 1.1213f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2343f, -1.8207f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.392f, 0.8849f, 0.5875f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.078f, 0.137f, 0.247f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4175f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1705.0f;
}
if (d.slug == "chevrolay-excess-3500-live-truck-eyewitless-7") { // livetruck
    d.reworked = true; d.twoDoors = true;
    d.length = 6.5347f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 1.0038f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1612f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.328f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.5498f; d.tailHeight = 2.371f; d.windshieldBase = 0.7049f; d.roofFront = 1.5793f; d.roofBack = 2.3785f; d.backlightBase = 2.7285f;
    d.tumblehome = 0.8463f;
    d.driverHips = {0.46f, 1.21f, 1.1836f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0791f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6762f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7364f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6436f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.945f, 0.949f, 0.953f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6436f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 4600.0f;
}
if (d.slug == "chevrolay-excess-3500-live-truck-nbsee-5") { // livetruck
    d.reworked = true; d.twoDoors = true;
    d.length = 6.5347f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 1.0038f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1612f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.328f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.5498f; d.tailHeight = 2.371f; d.windshieldBase = 0.7049f; d.roofFront = 1.5793f; d.roofBack = 2.3785f; d.backlightBase = 2.7285f;
    d.tumblehome = 0.8463f;
    d.driverHips = {0.46f, 1.21f, 1.1836f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0791f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6762f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7364f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6436f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.945f, 0.949f, 0.953f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6436f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 4600.0f;
}
if (d.slug == "chevrolay-excess-3500-live-truck-wgn-ope-9") { // livetruck
    d.reworked = true; d.twoDoors = true;
    d.length = 6.5347f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 1.0038f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1612f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.328f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.5498f; d.tailHeight = 2.371f; d.windshieldBase = 0.7049f; d.roofFront = 1.5793f; d.roofBack = 2.3785f; d.backlightBase = 2.7285f;
    d.tumblehome = 0.8463f;
    d.driverHips = {0.46f, 1.21f, 1.1836f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0791f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6762f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7364f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6436f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.945f, 0.949f, 0.953f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6436f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 4600.0f;
}
if (d.slug == "chevrolay-excess-3500-removal-van") { // removal
    d.reworked = true; d.twoDoors = true;
    d.length = 6.514f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 1.0038f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1555f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.327f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.5498f; d.tailHeight = 2.3992f; d.windshieldBase = 0.7049f; d.roofFront = 1.5793f; d.roofBack = 2.3785f; d.backlightBase = 2.7285f;
    d.tumblehome = 0.8459f;
    d.driverHips = {0.46f, 1.21f, 1.1732f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0688f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6658f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7468f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6332f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.114f, 0.129f, 0.153f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6332f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 3400.0f;
}
if (d.slug == "chevrolay-excess-3500-sng-truck-faux-32") { // livetruck
    d.reworked = true; d.twoDoors = true;
    d.length = 6.5347f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 1.0038f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1612f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.328f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.8395f; d.tailHeight = 2.371f; d.windshieldBase = 0.7049f; d.roofFront = 1.5793f; d.roofBack = 2.3785f; d.backlightBase = 2.7285f;
    d.tumblehome = 0.8463f;
    d.driverHips = {0.46f, 1.21f, 1.1836f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0791f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6762f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7364f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6436f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.945f, 0.949f, 0.953f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6436f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 4600.0f;
}
if (d.slug == "corliss-la-reina-64") { // reina
    d.reworked = true; d.twoDoors = true;
    d.length = 5.3722f; d.width = 2.0408f; d.roofHeight = 1.3304f; d.frontOverhang = 0.8411f; d.wheelbase = 3.02f; d.wheelRadius = 0.2891f;
    d.rearWheelRadius = 0.2891f; d.tyreWidth = 0.1563f; d.rearTyreWidth = 0.1563f; d.frontTrack = 1.7372f; d.rearTrack = 1.7661f; d.clearance = 0.1443f;
    d.bumperFront = 0.2614f; d.bumperRear = 0.307f; d.beltFront = 0.9328f; d.beltRear = 0.9528f; d.noseHeight = 0.7714f; d.cowlHeight = 0.891f;
    d.deckHeight = 1.0031f; d.tailHeight = 0.863f; d.windshieldBase = 1.3968f; d.roofFront = 1.8687f; d.roofBack = 3.3993f; d.backlightBase = 3.7394f;
    d.tumblehome = 0.6241f;
    d.driverHips = {0.394f, 0.44f, 0.295f}; d.hasRearSeat = true; d.rearSeatZ = -0.525f;
    d.tailpipes = {glm::vec3(0.55f, 0.335f, -2.585f), glm::vec3(-0.55f, 0.335f, -2.585f)};
    d.hinges = {{"door_front", {0.9919f, 0.5f, 1.2623f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8553f, 1.3301f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9121f, -1.3014f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.394f, 0.765f, 0.885f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.541f, 0.063f, 0.282f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.655f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "dodgy-chargeback-pursuit") { // pursuit
    d.reworked = true; d.twoDoors = false;
    d.length = 5.2314f; d.width = 1.904f; d.roofHeight = 1.4578f; d.frontOverhang = 1.064f; d.wheelbase = 3.05f; d.wheelRadius = 0.3634f;
    d.rearWheelRadius = 0.3634f; d.tyreWidth = 0.245f; d.rearTyreWidth = 0.245f; d.frontTrack = 1.579f; d.rearTrack = 1.585f; d.clearance = 0.1364f;
    d.bumperFront = 0.29f; d.bumperRear = 0.2869f; d.beltFront = 1.0247f; d.beltRear = 1.0447f; d.noseHeight = 0.7798f; d.cowlHeight = 1.0297f;
    d.deckHeight = 1.1463f; d.tailHeight = 1.1292f; d.windshieldBase = 1.4299f; d.roofFront = 2.1463f; d.roofBack = 2.8452f; d.backlightBase = 4.4876f;
    d.tumblehome = 0.6405f;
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
    d.rearWheelRadius = 0.3643f; d.tyreWidth = 0.2475f; d.rearTyreWidth = 0.2474f; d.frontTrack = 1.579f; d.rearTrack = 1.585f; d.clearance = 0.1364f;
    d.bumperFront = 0.1589f; d.bumperRear = 0.2869f; d.beltFront = 1.0247f; d.beltRear = 1.0447f; d.noseHeight = 0.8127f; d.cowlHeight = 1.0297f;
    d.deckHeight = 1.1463f; d.tailHeight = 1.1292f; d.windshieldBase = 1.308f; d.roofFront = 2.0244f; d.roofBack = 3.7376f; d.backlightBase = 4.3657f;
    d.tumblehome = 0.6402f;
    d.driverHips = {0.385f, 0.4599f, -0.0924f}; d.hasRearSeat = true; d.rearSeatZ = -1.0024f;
    d.tailpipes = {glm::vec3(0.6f, 0.3349f, -2.4874f), glm::vec3(-0.6f, 0.3349f, -2.4874f)};
    d.hinges = {{"door_front", {0.9424f, 0.4999f, 1.0169f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9449f, 0.4999f, -0.1159f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1406f, 1.1876f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2283f, -1.8707f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.385f, 0.8799f, 0.5876f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.698f, 0.22f, 0.059f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4826f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1935.0f;
}
if (d.slug == "elgone-pelicant-sweeper") { // sweeper
    d.reworked = true; d.twoDoors = true;
    d.length = 6.347f; d.width = 2.39f; d.roofHeight = 2.854f; d.frontOverhang = 1.7386f; d.wheelbase = 3.55f; d.wheelRadius = 0.525f;
    d.rearWheelRadius = 0.383f; d.tyreWidth = 0.2704f; d.rearTyreWidth = 0.2098f; d.frontTrack = 2.09f; d.rearTrack = 0.324f; d.clearance = 0.08f;
    d.bumperFront = 0.9906f; d.bumperRear = 0.89f; d.beltFront = 1.326f; d.beltRear = 1.346f; d.noseHeight = 0.769f; d.cowlHeight = 1.7449f;
    d.deckHeight = 2.845f; d.tailHeight = 2.1042f; d.windshieldBase = 1.2869f; d.roofFront = 1.4129f; d.roofBack = 2.4426f; d.backlightBase = 2.7926f;
    d.tumblehome = 0.8201f;
    d.driverHips = {0.6f, 1.81f, 0.7999f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.68f, 2.56f, -2.5171f)};
    d.hinges = {{"door_front", {0.992f, 2.0f, 0.6479f}, {0.0f, 1.0f, 0.0f}, 88.0f, 0.0f}, {"steering", {0.655f, 1.854f, 1.3799f}, {0.0f, 0.853f, -0.5219f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.941f, 0.541f, 0.11f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.04f;
    d.physics.maxSteerDegrees = 72.0f;
    d.physics.mass = 7200.0f;
}
if (d.slug == "falke-6r") { // falke
    d.reworked = true; d.twoDoors = true;
    d.length = 4.5276f; d.width = 1.9577f; d.roofHeight = 1.3f; d.frontOverhang = 0.9338f; d.wheelbase = 2.45f; d.wheelRadius = 0.3398f;
    d.rearWheelRadius = 0.3582f; d.tyreWidth = 0.2475f; d.rearTyreWidth = 0.308f; d.frontTrack = 1.4547f; d.rearTrack = 1.565f; d.clearance = 0.1098f;
    d.bumperFront = 0.1189f; d.bumperRear = 0.2738f; d.beltFront = 0.9318f; d.beltRear = 0.9518f; d.noseHeight = 0.5975f; d.cowlHeight = 0.9189f;
    d.deckHeight = 1.0361f; d.tailHeight = 1.0975f; d.windshieldBase = 1.2899f; d.roofFront = 2.0018f; d.roofBack = 2.9095f; d.backlightBase = 3.6274f;
    d.tumblehome = 0.5457f;
    d.driverHips = {0.354f, 0.4299f, 0.005f}; d.hasRearSeat = true; d.rearSeatZ = -0.675f;
    d.tailpipes = {glm::vec3(0.2f, 0.3599f, -2.225f), glm::vec3(-0.2f, 0.3599f, -2.225f)};
    d.hinges = {{"door_front", {0.8986f, 0.4999f, 0.7724f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8466f, 1.074f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.02f, -1.4218f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.354f, 0.7699f, 0.595f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.184f, 0.373f, 0.561f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "fontainebleh-revoltin-48-flatbed") { // tollgate_plank_48
    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)
    d.length = 14.7601f; d.width = 2.604f; d.frontOverhang = 0.8655f; d.wheelbase = 3.073f; d.wheelRadius = 0.5075f; d.tyreWidth = 0.283f; d.rimRadius = 0.286f;
    d.frontTrack = d.rearTrack = 1.816f; d.fifthWheelZ = 6.5145f; d.couplingHeight = 1.252f; d.landingShoe = {0.62f, 0.322f, 3.7115f};
    d.physics.centerOfMassForward += d.physics.axleCenter - -4.92f; d.physics.axleCenter = -4.92f; // the load stays where it was
    d.physics.mass = 4990.0f + d.cargoMass; d.physics.suspensionTravel = 0.17f;
    d.hinges = {{"part_landing_legs", {0.62f, 0.322f, 3.7115f}, {0.0f, -1.0f, -0.0f}, 0.0f, 0.31f}, {"part_landing_crank", {0.765f, 0.822f, 3.7115f}, {1.0f, 0.0f, -0.0f}, 5040.0f, 0.0f}, {"part_axle_front", {0.0f, 0.612f, -2.8835f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}, {"part_axle_rear", {0.0f, 0.612f, -5.9565f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}};
}
if (d.slug == "fraud-econo-lie-ambulance") { // ambulance
    d.reworked = true; d.twoDoors = true;
    d.length = 6.9147f; d.width = 2.402f; d.roofHeight = 2.9f; d.frontOverhang = 0.9997f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.75f; d.rearTrack = 2.09f; d.clearance = 0.1555f;
    d.bumperFront = 0.3508f; d.bumperRear = 0.44f; d.beltFront = 1.4498f; d.beltRear = 1.4698f; d.noseHeight = 1.1448f; d.cowlHeight = 1.4268f;
    d.deckHeight = 1.9746f; d.tailHeight = 2.83f; d.windshieldBase = 0.7922f; d.roofFront = 1.9637f; d.roofBack = 2.3744f; d.backlightBase = 2.7244f;
    d.tumblehome = 0.95f;
    d.driverHips = {0.46f, 1.21f, 1.3777f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.2733f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2636f, 2.8702f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.5423f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.8377f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.953f, 0.957f, 0.957f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.8377f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 5600.0f;
}
if (d.slug == "fraud-econo-lie-kennel-van") { // kennel
    d.reworked = true; d.twoDoors = true;
    d.length = 6.5099f; d.width = 2.1694f; d.roofHeight = 2.5928f; d.frontOverhang = 0.9997f; d.wheelbase = 4.0f; d.wheelRadius = 0.3869f;
    d.rearWheelRadius = 0.3869f; d.tyreWidth = 0.2298f; d.rearTyreWidth = 0.2298f; d.frontTrack = 1.75f; d.rearTrack = 1.73f; d.clearance = 0.1555f;
    d.bumperFront = 0.3512f; d.bumperRear = 0.327f; d.beltFront = 1.4497f; d.beltRear = 1.4697f; d.noseHeight = 1.1439f; d.cowlHeight = 1.4282f;
    d.deckHeight = 2.5498f; d.tailHeight = 2.3992f; d.windshieldBase = 0.7008f; d.roofFront = 1.5752f; d.roofBack = 2.3744f; d.backlightBase = 2.7244f;
    d.tumblehome = 0.8374f;
    d.driverHips = {0.46f, 1.21f, 1.1753f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.0032f, 1.18f, 2.0708f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2638f, 2.6679f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3869f, -1.7447f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.42f, 1.6353f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.941f, 0.941f, 0.925f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.6353f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 40.0f;
    d.physics.mass = 3900.0f;
}
if (d.slug == "fraud-exploiter") { // trailmaster
    d.reworked = true; d.twoDoors = false;
    d.length = 5.0526f; d.width = 2.0f; d.roofHeight = 1.7759f; d.frontOverhang = 0.8667f; d.wheelbase = 3.02f; d.wheelRadius = 0.3943f;
    d.rearWheelRadius = 0.3943f; d.tyreWidth = 0.2549f; d.rearTyreWidth = 0.2549f; d.frontTrack = 1.661f; d.rearTrack = 1.661f; d.clearance = 0.1948f;
    d.bumperFront = 0.2549f; d.bumperRear = 0.3949f; d.beltFront = 1.1647f; d.beltRear = 1.1847f; d.noseHeight = 1.0132f; d.cowlHeight = 1.1808f;
    d.deckHeight = 1.6607f; d.tailHeight = 1.383f; d.windshieldBase = 1.1182f; d.roofFront = 1.7556f; d.roofBack = 4.7708f; d.backlightBase = 4.8998f;
    d.tumblehome = 0.6379f;
    d.driverHips = {0.42f, 0.7549f, 0.1196f}; d.hasRearSeat = true; d.rearSeatZ = -0.8004f;
    d.tailpipes = {glm::vec3(0.62f, 0.4399f, -2.4254f), glm::vec3(-0.62f, 0.4399f, -2.4254f)};
    d.hinges = {{"door_front", {1.0072f, 0.4999f, 1.1983f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9942f, 0.4999f, 0.076f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.299f, 1.3674f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.7387f, -1.9605f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.42f, 1.0249f, 0.7996f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.114f, 0.231f, 0.208f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5496f;
    d.physics.suspensionTravel = 0.16f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2010.0f;
}
if (d.slug == "fraud-f-1500-ridgeback") { // ridgeback
    d.reworked = true; d.twoDoors = false;
    d.length = 6.0446f; d.width = 2.2013f; d.roofHeight = 1.9858f; d.frontOverhang = 1.0959f; d.wheelbase = 3.68f; d.wheelRadius = 0.4363f;
    d.rearWheelRadius = 0.4363f; d.tyreWidth = 0.3206f; d.rearTyreWidth = 0.3206f; d.frontTrack = 1.813f; d.rearTrack = 1.813f; d.clearance = 0.4231f;
    d.bumperFront = 0.651f; d.bumperRear = 0.5728f; d.beltFront = 1.4317f; d.beltRear = 1.4517f; d.noseHeight = 1.3011f; d.cowlHeight = 1.3011f;
    d.deckHeight = 1.497f; d.tailHeight = 1.4824f; d.windshieldBase = 0.1456f; d.roofFront = 0.1499f; d.roofBack = 3.9509f; d.backlightBase = 4.0896f;
    d.tumblehome = 0.6332f;
    d.driverHips = {0.42f, 1.0249f, 0.0965f}; d.hasRearSeat = true; d.rearSeatZ = -0.7485f;
    d.tailpipes = {glm::vec3(-0.8775f, 0.552f, -2.6356f)};
    d.hinges = {{"door_front", {0.9975f, 0.4999f, 1.215f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9881f, 0.4999f, 0.1029f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.5348f, 1.4239f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.0144f, -2.9598f}, {-1.0f, -0.0f, -0.0f}, 90.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.4363f, -1.7535f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.42f, 1.2699f, 0.7765f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.659f, 0.573f, 0.416f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.7065f;
    d.physics.suspensionTravel = 0.165f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 2540.0f;
}
if (d.slug == "fraud-f-1500") { // g1500
    d.reworked = true; d.twoDoors = false;
    d.length = 5.9326f; d.width = 2.024f; d.roofHeight = 1.8858f; d.frontOverhang = 0.9838f; d.wheelbase = 3.68f; d.wheelRadius = 0.4073f;
    d.rearWheelRadius = 0.4073f; d.tyreWidth = 0.2678f; d.rearTyreWidth = 0.2678f; d.frontTrack = 1.669f; d.rearTrack = 1.669f; d.clearance = 0.323f;
    d.bumperFront = 0.4229f; d.bumperRear = 0.4727f; d.beltFront = 1.3317f; d.beltRear = 1.3517f; d.noseHeight = 1.0387f; d.cowlHeight = 1.3259f;
    d.deckHeight = 1.397f; d.tailHeight = 1.3872f; d.windshieldBase = 1.4249f; d.roofFront = 2.0411f; d.roofBack = 3.8388f; d.backlightBase = 3.9776f;
    d.tumblehome = 0.6897f;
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
    d.length = 8.9358f; d.width = 2.3915f; d.roofHeight = 2.3379f; d.frontOverhang = 1.1358f; d.wheelbase = 5.2f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3606f;
    d.bumperFront = 0.5399f; d.bumperRear = 0.5349f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.7742f;
    d.deckHeight = 1.1999f; d.tailHeight = 1.1999f; d.windshieldBase = 1.7035f; d.roofFront = 2.139f; d.roofBack = 2.8491f; d.backlightBase = 3.1991f;
    d.tumblehome = 0.6447f;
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
    d.length = 9.4939f; d.width = 2.4999f; d.roofHeight = 2.3379f; d.frontOverhang = 1.1369f; d.wheelbase = 5.3f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3613f;
    d.bumperFront = 0.5403f; d.bumperRear = 0.4091f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.7742f;
    d.deckHeight = 2.6089f; d.tailHeight = 1.3044f; d.windshieldBase = 1.7046f; d.roofFront = 2.1401f; d.roofBack = 2.8502f; d.backlightBase = 3.2002f;
    d.tumblehome = 0.6181f;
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
if (d.slug == "freightlurker-roadhog-590") { // overland_590
    d.reworked = true; d.twoDoors = true;
    d.length = 8.0957f; d.width = 2.516f; d.roofHeight = 3.0271f; d.frontOverhang = 0.949f; d.wheelbase = 5.7f; d.wheelRadius = 0.5251f;
    d.rearWheelRadius = 0.5252f; d.tyreWidth = 0.279f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.06f; d.rearTrack = 1.81f; d.clearance = 0.2631f;
    d.bumperFront = 0.3321f; d.bumperRear = 0.1723f; d.beltFront = 2.0179f; d.beltRear = 2.0179f; d.noseHeight = 2.0641f; d.cowlHeight = 2.1179f;
    d.deckHeight = 1.0821f; d.tailHeight = 1.0821f; d.windshieldBase = 2.0597f; d.roofFront = 2.2727f; d.roofBack = 4.8988f; d.backlightBase = 4.9588f;
    d.tumblehome = 0.8086f;
    d.driverHips = {0.5f, 1.7571f, 1.1488f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.9f, 4.0721f, -1.1012f), glm::vec3(-0.9f, 4.0721f, -1.1012f)};
    d.hinges = {{"door_front", {1.006f, 1.9271f, 1.8391f}, {0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {0.0f, 0.6471f, 3.8739f}, {1.0f, 0.0f, -0.0f}, 36.0f, 0.0f}, {"steering", {0.5f, 1.9371f, 1.5037f}, {0.0f, 0.9203f, -0.3911f}, 170.0f, 0.0f}};
    d.tandemSpread = 1.32f;
    d.duals = false; d.fifthWheelZ = -2.7012f; d.couplingHeight = 1.2321f; // (each drive wheel is modelled with both its tyres)
    if (d.paints.size() == 1) d.paints = {{0.043f, 0.235f, 0.525f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.17f;
    d.physics.maxSteerDegrees = 31.0f;
}
if (d.slug == "garland-crestway-coupe") { // crestcoupe
    d.reworked = true; d.twoDoors = true;
    d.length = 5.1018f; d.width = 1.842f; d.roofHeight = 1.5042f; d.frontOverhang = 0.8825f; d.wheelbase = 2.921f; d.wheelRadius = 0.352f;
    d.rearWheelRadius = 0.352f; d.tyreWidth = 0.1711f; d.rearTyreWidth = 0.1711f; d.frontTrack = 1.48f; d.rearTrack = 1.488f; d.clearance = 0.1457f;
    d.bumperFront = 0.3697f; d.bumperRear = 0.3697f; d.beltFront = 0.9863f; d.beltRear = 1.0063f; d.noseHeight = 0.8213f; d.cowlHeight = 1.1519f;
    d.deckHeight = 1.0314f; d.tailHeight = 0.8075f; d.windshieldBase = 1.6943f; d.roofFront = 2.0834f; d.roofBack = 3.1183f; d.backlightBase = 4.0756f;
    d.tumblehome = 0.5831f;
    d.driverHips = {0.38f, 0.562f, -0.2271f}; d.hasRearSeat = true; d.rearSeatZ = -1.0771f;
    d.tailpipes = {glm::vec3(0.462f, 0.28f, -2.4171f)};
    d.hinges = {{"door_front", {0.9226f, 0.5f, 0.6221f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.1918f, 0.9071f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.108f, -1.6263f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.352f, -1.2526f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.38f, 0.9f, 0.3079f}, {-0.0f, 0.3939f, -0.9191f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.627f, 0.11f, 0.102f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.3529f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 34.0f;
    d.physics.mass = 1500.0f;
}
if (d.slug == "garland-crestway-estate") { // crestestate
    d.reworked = true; d.twoDoors = false;
    d.length = 5.1018f; d.width = 1.842f; d.roofHeight = 1.5332f; d.frontOverhang = 0.8825f; d.wheelbase = 2.921f; d.wheelRadius = 0.352f;
    d.rearWheelRadius = 0.352f; d.tyreWidth = 0.1711f; d.rearTyreWidth = 0.1711f; d.frontTrack = 1.48f; d.rearTrack = 1.488f; d.clearance = 0.1456f;
    d.bumperFront = 0.3697f; d.bumperRear = 0.3697f; d.beltFront = 0.9863f; d.beltRear = 1.0063f; d.noseHeight = 0.8213f; d.cowlHeight = 1.1478f;
    d.deckHeight = 1.0269f; d.tailHeight = 0.9119f; d.windshieldBase = 1.6941f; d.roofFront = 2.0829f; d.roofBack = 3.1212f; d.backlightBase = 4.8214f;
    d.tumblehome = 0.5736f;
    d.driverHips = {0.38f, 0.57f, -0.2271f}; d.hasRearSeat = true; d.rearSeatZ = -1.0771f;
    d.tailpipes = {glm::vec3(0.462f, 0.28f, -2.4171f)};
    d.hinges = {{"door_front", {0.9226f, 0.5f, 0.6221f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.92f, 0.5f, -0.3602f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.193f, 0.9071f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.352f, -1.2526f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.38f, 0.9f, 0.3079f}, {-0.0f, 0.3939f, -0.9191f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.184f, 0.373f, 0.322f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.3729f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 34.0f;
    d.physics.mass = 1590.0f;
}
if (d.slug == "garland-crestway") { // crestway
    d.reworked = true; d.twoDoors = false;
    d.length = 5.1018f; d.width = 1.842f; d.roofHeight = 1.5484f; d.frontOverhang = 0.8825f; d.wheelbase = 2.921f; d.wheelRadius = 0.352f;
    d.rearWheelRadius = 0.352f; d.tyreWidth = 0.1711f; d.rearTyreWidth = 0.1711f; d.frontTrack = 1.48f; d.rearTrack = 1.488f; d.clearance = 0.1456f;
    d.bumperFront = 0.3697f; d.bumperRear = 0.3697f; d.beltFront = 0.9863f; d.beltRear = 1.0063f; d.noseHeight = 0.8213f; d.cowlHeight = 1.1467f;
    d.deckHeight = 1.0097f; d.tailHeight = 0.8048f; d.windshieldBase = 1.6942f; d.roofFront = 2.0835f; d.roofBack = 3.1193f; d.backlightBase = 4.107f;
    d.tumblehome = 0.6006f;
    d.driverHips = {0.38f, 0.57f, -0.2271f}; d.hasRearSeat = true; d.rearSeatZ = -1.0771f;
    d.tailpipes = {glm::vec3(0.462f, 0.28f, -2.4171f)};
    d.hinges = {{"door_front", {0.9226f, 0.5f, 0.622f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9199f, 0.5f, -0.3602f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1924f, 0.9071f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.1086f, -1.6266f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.352f, -1.2526f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.38f, 0.9f, 0.3079f}, {-0.0f, 0.3939f, -0.9191f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.365f, 0.561f, 0.58f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.3729f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 34.0f;
    d.physics.mass = 1460.0f;
}
if (d.slug == "garland-fleetway") { // fleetway
    d.reworked = true; d.twoDoors = false;
    d.length = 5.0825f; d.width = 1.847f; d.roofHeight = 1.6863f; d.frontOverhang = 0.8698f; d.wheelbase = 2.946f; d.wheelRadius = 0.358f;
    d.rearWheelRadius = 0.358f; d.tyreWidth = 0.1534f; d.rearTyreWidth = 0.1534f; d.frontTrack = 1.484f; d.rearTrack = 1.524f; d.clearance = 0.1954f;
    d.bumperFront = 0.415f; d.bumperRear = 0.415f; d.beltFront = 1.1164f; d.beltRear = 1.1364f; d.noseHeight = 0.5598f; d.cowlHeight = 1.3282f;
    d.deckHeight = 1.1511f; d.tailHeight = 0.7137f; d.windshieldBase = 1.7985f; d.roofFront = 2.0685f; d.roofBack = 3.1036f; d.backlightBase = 4.0289f;
    d.tumblehome = 0.4388f;
    d.driverHips = {0.33f, 0.71f, -0.2216f}; d.hasRearSeat = true; d.rearSeatZ = -1.0216f;
    d.tailpipes = {glm::vec3(0.42f, 0.3f, -2.4016f)};
    d.hinges = {{"door_front", {0.8475f, 0.5f, 0.5802f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.8263f, 0.5f, -0.3022f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.3376f, 0.8095f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2282f, -1.5288f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.358f, -1.2746f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.33f, 1.03f, 0.3084f}, {-0.0f, 0.4226f, -0.9063f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.2f, 0.275f, 0.247f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.2584f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 33.0f;
    d.physics.mass = 1460.0f;
}
if (d.slug == "garland-hauler") { // hauler
    d.reworked = true; d.twoDoors = true;
    d.length = 4.8069f; d.width = 1.88f; d.roofHeight = 1.8336f; d.frontOverhang = 0.827f; d.wheelbase = 2.896f; d.wheelRadius = 0.362f;
    d.rearWheelRadius = 0.362f; d.tyreWidth = 0.1711f; d.rearTyreWidth = 0.1711f; d.frontTrack = 1.537f; d.rearTrack = 1.549f; d.clearance = 0.3324f;
    d.bumperFront = 0.47f; d.bumperRear = 0.3683f; d.beltFront = 1.2383f; d.beltRear = 1.2583f; d.noseHeight = 0.7224f; d.cowlHeight = 1.3543f;
    d.deckHeight = 1.1707f; d.tailHeight = 0.9756f; d.windshieldBase = 1.3827f; d.roofFront = 1.6202f; d.roofBack = 2.5441f; d.backlightBase = 2.6741f;
    d.tumblehome = 0.6022f;
    d.driverHips = {0.38f, 0.9f, 0.0684f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.4f, 0.392f, -2.3416f)};
    d.hinges = {{"door_front", {0.9218f, 0.5f, 0.8358f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.4132f, 1.0883f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.71f, -2.2956f}, {-1.0f, -0.0f, -0.0f}, 87.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.362f, -1.3196f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.362f, 1.5764f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.38f, 1.22f, 0.5834f}, {-0.0f, 0.6018f, -0.7986f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.753f, 0.541f, 0.118f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5134f;
    d.physics.suspensionTravel = 0.14f;
    d.physics.maxSteerDegrees = 33.0f;
    d.physics.mass = 1480.0f;
}
if (d.slug == "great-drain-everlast-53-dry-van") { // tollgate_longbox_53
    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)
    d.length = 16.3593f; d.width = 2.6265f; d.frontOverhang = 1.0705f; d.wheelbase = 1.245f; d.wheelRadius = 0.5075f; d.tyreWidth = 0.283f; d.rimRadius = 0.286f;
    d.frontTrack = d.rearTrack = 1.816f; d.fifthWheelZ = 7.1092f; d.couplingHeight = 1.252f; d.landingShoe = {0.62f, 0.322f, 4.3912f};
    d.physics.centerOfMassForward += d.physics.axleCenter - -6.2763f; d.physics.axleCenter = -6.2763f; // the load stays where it was
    d.physics.mass = 6350.0f + d.cargoMass; d.physics.suspensionTravel = 0.17f;
    d.hinges = {{"part_landing_legs", {0.62f, 0.322f, 4.3912f}, {0.0f, -1.0f, -0.0f}, 0.0f, 0.31f}, {"part_landing_crank", {0.765f, 1.07f, 4.3912f}, {1.0f, 0.0f, -0.0f}, 5040.0f, 0.0f}, {"part_axle_front", {0.0f, 0.612f, -5.1538f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}, {"part_axle_rear", {0.0f, 0.612f, -6.3988f}, {1.0f, 0.0f, 0.0f}, 0.0f, 0.5f}};
}
if (d.slug == "halden-custom") { // halden
    d.reworked = true; d.twoDoors = false;
    d.length = 5.0559f; d.width = 1.836f; d.roofHeight = 1.6014f; d.frontOverhang = 0.8777f; d.wheelbase = 2.896f; d.wheelRadius = 0.352f;
    d.rearWheelRadius = 0.352f; d.tyreWidth = 0.1711f; d.rearTyreWidth = 0.1711f; d.frontTrack = 1.432f; d.rearTrack = 1.44f; d.clearance = 0.1455f;
    d.bumperFront = 0.4f; d.bumperRear = 0.4f; d.beltFront = 1.0363f; d.beltRear = 1.0563f; d.noseHeight = 0.8754f; d.cowlHeight = 1.2384f;
    d.deckHeight = 1.0754f; d.tailHeight = 0.827f; d.windshieldBase = 1.6873f; d.roofFront = 2.0205f; d.roofBack = 3.0842f; d.backlightBase = 4.0475f;
    d.tumblehome = 0.578f;
    d.driverHips = {0.36f, 0.62f, -0.2177f}; d.hasRearSeat = true; d.rearSeatZ = -1.0527f;
    d.tailpipes = {glm::vec3(0.44f, 0.28f, -2.4027f)};
    d.hinges = {{"door_front", {0.9192f, 0.5f, 0.6994f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9171f, 0.5f, -0.2883f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.2707f, 0.9367f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.169f, -1.6061f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.352f, -1.2457f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.36f, 0.945f, 0.3323f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.29f, 0.078f, 0.125f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.3173f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 34.0f;
    d.physics.mass = 1470.0f;
}
if (d.slug == "harlan-hexen-wb") { // hexen
    d.reworked = true; d.twoDoors = true;
    d.length = 5.0111f; d.width = 2.1095f; d.roofHeight = 1.4461f; d.frontOverhang = 0.9996f; d.wheelbase = 2.95f; d.wheelRadius = 0.3608f;
    d.rearWheelRadius = 0.3608f; d.tyreWidth = 0.3081f; d.rearTyreWidth = 0.308f; d.frontTrack = 1.635f; d.rearTrack = 1.655f; d.clearance = 0.1401f;
    d.bumperFront = 0.1579f; d.bumperRear = 0.3549f; d.beltFront = 1.0346f; d.beltRear = 1.0546f; d.noseHeight = 0.852f; d.cowlHeight = 1.0242f;
    d.deckHeight = 1.1173f; d.tailHeight = 1.1297f; d.windshieldBase = 1.5455f; d.roofFront = 2.2546f; d.roofBack = 3.5452f; d.backlightBase = 4.2031f;
    d.tumblehome = 0.5839f;
    d.driverHips = {0.382f, 0.5199f, -0.2091f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.62f, 0.4099f, -2.4691f), glm::vec3(-0.62f, 0.4099f, -2.4691f)};
    d.hinges = {{"door_front", {0.9786f, 0.4999f, 0.898f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9745f, 0.9492f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.087f, -1.7743f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.382f, 0.8599f, 0.3809f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.353f, 0.102f, 0.549f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.2709f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "harlan-nomad-boogie") { // nomad
    d.reworked = true; d.twoDoors = true;
    d.length = 4.7505f; d.width = 2.0672f; d.roofHeight = 1.9291f; d.frontOverhang = 0.8542f; d.wheelbase = 2.8f; d.wheelRadius = 0.3435f;
    d.rearWheelRadius = 0.3528f; d.tyreWidth = 0.2549f; d.rearTyreWidth = 0.2943f; d.frontTrack = 1.6714f; d.rearTrack = 1.655f; d.clearance = 0.1297f;
    d.bumperFront = 0.343f; d.bumperRear = 0.29f; d.beltFront = 1.2237f; d.beltRear = 1.2437f; d.noseHeight = 1.092f; d.cowlHeight = 1.1973f;
    d.deckHeight = 1.8554f; d.tailHeight = 1.8004f; d.windshieldBase = 0.6131f; d.roofFront = 1.1297f; d.roofBack = 4.584f; d.backlightBase = 4.6944f;
    d.tumblehome = 0.7104f;
    d.driverHips = {0.4f, 0.82f, 0.741f}; d.hasRearSeat = true; d.rearSeatZ = -1.329f;
    d.tailpipes = {glm::vec3(0.74f, 0.33f, -2.339f), glm::vec3(-0.74f, 0.33f, -2.339f), glm::vec3(0.64f, 0.33f, -2.339f), glm::vec3(-0.64f, 0.33f, -2.339f)};
    d.hinges = {{"door_front", {1.0319f, 0.5f, 1.5482f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.1599f, 1.8051f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.8254f, -2.0471f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.4f, 1.06f, 1.241f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.353f, 0.165f, 0.063f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.641f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "hartwin-baron-s8") { // baron
    d.reworked = true; d.twoDoors = false;
    d.length = 4.9339f; d.width = 1.9714f; d.roofHeight = 1.4714f; d.frontOverhang = 0.8897f; d.wheelbase = 2.98f; d.wheelRadius = 0.364f;
    d.rearWheelRadius = 0.368f; d.tyreWidth = 0.2778f; d.rearTyreWidth = 0.2879f; d.frontTrack = 1.5434f; d.rearTrack = 1.595f; d.clearance = 0.1143f;
    d.bumperFront = 0.1439f; d.bumperRear = 0.3179f; d.beltFront = 1.0598f; d.beltRear = 1.0798f; d.noseHeight = 0.8051f; d.cowlHeight = 1.0439f;
    d.deckHeight = 1.1553f; d.tailHeight = 1.0783f; d.windshieldBase = 1.2308f; d.roofFront = 1.9795f; d.roofBack = 3.3903f; d.backlightBase = 4.0282f;
    d.tumblehome = 0.5892f;
    d.driverHips = {0.37f, 0.5199f, 0.2472f}; d.hasRearSeat = true; d.rearSeatZ = -0.6528f;
    d.tailpipes = {glm::vec3(0.6f, 0.3999f, -2.4228f), glm::vec3(-0.6f, 0.3999f, -2.4228f), glm::vec3(0.48f, 0.3999f, -2.4228f), glm::vec3(-0.48f, 0.3999f, -2.4228f)};
    d.hinges = {{"door_front", {0.9634f, 0.4999f, 1.1546f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9339f, 0.4999f, 0.0745f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9848f, 1.1929f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.1166f, -1.628f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.37f, 0.8599f, 0.8372f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.11f, 0.184f, 0.322f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5072f;
    d.physics.maxSteerDegrees = 30.0f;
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
    d.rearWheelRadius = 0.3254f; d.tyreWidth = 0.2172f; d.rearTyreWidth = 0.2171f; d.frontTrack = 1.509f; d.rearTrack = 1.515f; d.clearance = 0.1397f;
    d.bumperFront = 0.1699f; d.bumperRear = 0.2949f; d.beltFront = 1.0084f; d.beltRear = 1.0284f; d.noseHeight = 0.7802f; d.cowlHeight = 1.0304f;
    d.deckHeight = 1.0782f; d.tailHeight = 1.0537f; d.windshieldBase = 1.0155f; d.roofFront = 1.7064f; d.roofBack = 3.844f; d.backlightBase = 4.163f;
    d.tumblehome = 0.6286f;
    d.driverHips = {0.365f, 0.4449f, -0.1091f}; d.hasRearSeat = true; d.rearSeatZ = -0.9091f;
    d.tailpipes = {glm::vec3(0.52f, 0.3349f, -2.0791f), glm::vec3(-0.52f, 0.3349f, -2.0791f)};
    d.hinges = {{"door_front", {0.9066f, 0.4999f, 0.9402f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9043f, 0.4999f, -0.1226f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.1234f, 1.1031f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.3852f, -1.3858f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.365f, 0.8649f, 0.5709f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.541f, 0.078f, 0.125f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4959f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1398.0f;
}
if (d.slug == "internationale-snowstir-7400-plow") { // plow
    d.reworked = true; d.twoDoors = true;
    d.length = 8.2574f; d.width = 2.3919f; d.roofHeight = 2.3379f; d.frontOverhang = 2.0757f; d.wheelbase = 4.1f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3188f;
    d.bumperFront = 0.2829f; d.bumperRear = 0.4019f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 0.5418f; d.cowlHeight = 1.7743f;
    d.deckHeight = 3.4299f; d.tailHeight = 1.7149f; d.windshieldBase = 2.6434f; d.roofFront = 3.0789f; d.roofBack = 3.7889f; d.backlightBase = 4.1389f;
    d.tumblehome = 0.6449f;
    d.driverHips = {0.46f, 1.4499f, 0.653f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 1.3184f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 2.913f}, {1.0f, 0.0f, 0.0f}, 50.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -2.047f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5088f, 2.053f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 1.053f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.949f, 0.663f, 0.0f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.073f;
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 38.0f;
    d.physics.mass = 13600.0f;
}
if (d.slug == "internationale-workstir-patcher") { // patcher
    d.reworked = true; d.twoDoors = true;
    d.length = 8.3755f; d.width = 2.46f; d.roofHeight = 2.4752f; d.frontOverhang = 1.1358f; d.wheelbase = 5.0f; d.wheelRadius = 0.5089f;
    d.rearWheelRadius = 0.5089f; d.tyreWidth = 0.2741f; d.rearTyreWidth = 0.0f; d.frontTrack = 1.95f; d.rearTrack = 2.15f; d.clearance = 0.3606f;
    d.bumperFront = 0.5399f; d.bumperRear = 0.2498f; d.beltFront = 1.7362f; d.beltRear = 1.7562f; d.noseHeight = 1.3015f; d.cowlHeight = 1.7742f;
    d.deckHeight = 1.9516f; d.tailHeight = 0.9758f; d.windshieldBase = 1.7035f; d.roofFront = 2.139f; d.roofBack = 2.8491f; d.backlightBase = 3.1991f;
    d.tumblehome = 0.9421f;
    d.driverHips = {0.46f, 1.4499f, 1.652f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.14f, 0.5199f, 0.582f)};
    d.hinges = {{"door_front", {0.96f, 1.2499f, 2.3174f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8599f, 3.912f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5088f, -1.948f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5088f, 3.052f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.46f, 1.5999f, 2.052f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.949f, 0.663f, 0.0f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 3.072f;
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 38.0f;
    d.physics.mass = 10900.0f;
}
if (d.slug == "kazehara-kitsune-d-spec") { // kitsune
    d.reworked = true; d.twoDoors = true;
    d.length = 4.4721f; d.width = 2.0317f; d.roofHeight = 1.2689f; d.frontOverhang = 0.956f; d.wheelbase = 2.525f; d.wheelRadius = 0.3226f;
    d.rearWheelRadius = 0.3214f; d.tyreWidth = 0.2374f; d.rearTyreWidth = 0.2676f; d.frontTrack = 1.5661f; d.rearTrack = 1.585f; d.clearance = 0.1127f;
    d.bumperFront = 0.1139f; d.bumperRear = 0.2359f; d.beltFront = 0.9146f; d.beltRear = 0.9346f; d.noseHeight = 0.6224f; d.cowlHeight = 0.9211f;
    d.deckHeight = 0.9966f; d.tailHeight = 1.3514f; d.windshieldBase = 1.2996f; d.roofFront = 2.0798f; d.roofBack = 3.1291f; d.backlightBase = 3.737f;
    d.tumblehome = 0.5385f;
    d.driverHips = {0.342f, 0.4099f, -0.1225f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.5f, 0.3299f, -2.2025f), glm::vec3(-0.5f, 0.3299f, -2.2025f)};
    d.hinges = {{"door_front", {0.8905f, 0.4999f, 0.8245f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8381f, 0.923f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9773f, -1.5607f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.342f, 0.7499f, 0.4675f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.941f, 0.949f, 0.957f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.1175f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "kazehara-ronin-gtr-6") { // ronin
    d.reworked = true; d.twoDoors = true;
    d.length = 4.5186f; d.width = 1.9643f; d.roofHeight = 1.2743f; d.frontOverhang = 0.9932f; d.wheelbase = 2.55f; d.wheelRadius = 0.3306f;
    d.rearWheelRadius = 0.3446f; d.tyreWidth = 0.2576f; d.rearTyreWidth = 0.298f; d.frontTrack = 1.5093f; d.rearTrack = 1.555f; d.clearance = 0.1231f;
    d.bumperFront = 0.1239f; d.bumperRear = 0.2679f; d.beltFront = 0.9311f; d.beltRear = 0.9511f; d.noseHeight = 0.6103f; d.cowlHeight = 0.9484f;
    d.deckHeight = 0.9988f; d.tailHeight = 1.2606f; d.windshieldBase = 1.3693f; d.roofFront = 2.1213f; d.roofBack = 3.1587f; d.backlightBase = 3.8569f;
    d.tumblehome = 0.6039f;
    d.driverHips = {0.358f, 0.4299f, -0.1489f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.58f, 0.3299f, -2.2489f), glm::vec3(-0.58f, 0.3299f, -2.2489f)};
    d.hinges = {{"door_front", {0.9215f, 0.4999f, 0.7782f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8589f, 0.8882f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9815f, -1.6474f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.358f, 0.7699f, 0.4411f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.91f, 0.349f, 0.047f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.0911f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "lambo-not-revulto") { // fulmine
    d.reworked = true; d.twoDoors = true;
    d.length = 4.9445f; d.width = 2.024f; d.roofHeight = 1.1652f; d.frontOverhang = 1.0859f; d.wheelbase = 2.78f; d.wheelRadius = 0.3306f;
    d.rearWheelRadius = 0.3545f; d.tyreWidth = 0.2576f; d.rearTyreWidth = 0.3383f; d.frontTrack = 1.613f; d.rearTrack = 1.567f; d.clearance = 0.0909f;
    d.bumperFront = 0.1159f; d.bumperRear = 0.2452f; d.beltFront = 0.8325f; d.beltRear = 0.8525f; d.noseHeight = 0.4643f; d.cowlHeight = 0.8462f;
    d.deckHeight = 1.0374f; d.tailHeight = 0.9456f; d.windshieldBase = 1.3069f; d.roofFront = 2.0966f; d.roofBack = 3.0466f; d.backlightBase = 3.4647f;
    d.tumblehome = 0.5898f;
    d.driverHips = {0.385f, 0.2049f, -0.0336f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.115f, 0.3849f, -2.4436f), glm::vec3(-0.115f, 0.3849f, -2.4436f)};
    d.hinges = {{"door_front", {0.8671f, 0.8099f, 0.9463f}, {0.922f, -0.3872f, 0.0f}, 72.0f, 0.0f}, {"hood", {-0.0f, 0.8995f, 1.1304f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.104f, -1.0702f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"steering", {0.385f, 0.6249f, 0.6464f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.784f, 0.831f, 0.0f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.112f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1575.0f;
}
if (d.slug == "lenco-motive-barecat-armoured-car") { // bastion_rampart
    d.reworked = true; d.twoDoors = true;
    d.length = 6.262f; d.width = 2.3512f; d.roofHeight = 2.9115f; d.frontOverhang = 1.0047f; d.wheelbase = 4.2f; d.wheelRadius = 0.5219f;
    d.rearWheelRadius = 0.5219f; d.tyreWidth = 0.3391f; d.rearTyreWidth = 0.3391f; d.frontTrack = 2.03f; d.rearTrack = 2.03f; d.clearance = 0.486f;
    d.bumperFront = 0.5519f; d.bumperRear = 0.6123f; d.beltFront = 1.7872f; d.beltRear = 1.8072f; d.noseHeight = 1.803f; d.cowlHeight = 1.8869f;
    d.deckHeight = 2.1406f; d.tailHeight = 1.7467f; d.windshieldBase = 1.8512f; d.roofFront = 2.0884f; d.roofBack = 3.573f; d.backlightBase = 5.9689f;
    d.tumblehome = 0.4166f;
    d.driverHips = {0.56f, 1.3719f, 0.4663f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-0.7599f, 0.6453f, -2.923f)};
    d.hinges = {{"door_front", {1.1884f, 1.6694f, 1.2213f}, {0.0f, -1.0f, -0.0f}, 72.0f, 0.0f}, {"hood", {0.0f, 1.5969f, 1.4263f}, {-1.0f, 0.0f, -0.0f}, 62.0f, 0.0f}, {"steering", {0.56f, 1.7509f, 0.7892f}, {0.0f, 0.8949f, -0.4463f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.125f, 0.149f, 0.173f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.18f;
    d.physics.maxSteerDegrees = 30.0f;
    d.physics.mass = 7900.0f;
}
if (d.slug == "mack-n-cheese-granite-dump") { // ironhead_quarry_dump
    d.reworked = true; d.twoDoors = true;
    d.length = 9.806f; d.width = 2.4593f; d.roofHeight = 2.907f; d.frontOverhang = 1.2858f; d.wheelbase = 6.35f; d.wheelRadius = 0.5251f;
    d.rearWheelRadius = 0.5252f; d.tyreWidth = 0.279f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.06f; d.rearTrack = 1.81f; d.clearance = 0.1832f;
    d.bumperFront = 0.3421f; d.bumperRear = 1.1391f; d.beltFront = 1.9552f; d.beltRear = 1.9752f; d.noseHeight = 1.7905f; d.cowlHeight = 2.0552f;
    d.deckHeight = 3.0421f; d.tailHeight = 2.7171f; d.windshieldBase = 2.0988f; d.roofFront = 2.3046f; d.roofBack = 3.1705f; d.backlightBase = 3.5205f;
    d.tumblehome = 0.8013f;
    d.driverHips = {0.5f, 1.7571f, 1.9672f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.105f, 3.1521f, 1.2172f)};
    d.hinges = {{"door_front", {1.0321f, 1.9071f, 2.5358f}, {0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {0.0f, 0.6671f, 4.7072f}, {1.0f, 0.0f, -0.0f}, 38.0f, 0.0f}, {"steering", {0.5f, 1.9371f, 2.2921f}, {0.0f, 0.9203f, -0.3911f}, 170.0f, 0.0f}};
    d.tandemSpread = 1.32f;
    if (d.paints.size() == 1) d.paints = {{0.769f, 0.314f, 0.047f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.17f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 12800.0f;
}
if (d.slug == "mani-tex-mex-40124-boom-truck") { // liftway_40_boom
    d.reworked = true; d.twoDoors = true;
    d.length = 11.9998f; d.width = 2.4668f; d.roofHeight = 2.907f; d.frontOverhang = 1.2858f; d.wheelbase = 6.6f; d.wheelRadius = 0.5251f;
    d.rearWheelRadius = 0.5252f; d.tyreWidth = 0.279f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.06f; d.rearTrack = 1.81f; d.clearance = 0.1833f;
    d.bumperFront = 0.3421f; d.bumperRear = 1.8074f; d.beltFront = 1.9552f; d.beltRear = 1.9752f; d.noseHeight = 1.7626f; d.cowlHeight = 2.0552f;
    d.deckHeight = 1.3619f; d.tailHeight = 3.4764f; d.windshieldBase = 2.0988f; d.roofFront = 2.3046f; d.roofBack = 3.1705f; d.backlightBase = 3.5205f;
    d.tumblehome = 0.7984f;
    d.driverHips = {0.5f, 1.7571f, 3.0641f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.1971f, 0.5031f, 1.5951f)};
    d.hinges = {{"door_front", {1.0321f, 1.9071f, 3.6327f}, {0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {0.0f, 0.6671f, 5.8041f}, {1.0f, 0.0f, -0.0f}, 38.0f, 0.0f}, {"steering", {0.5f, 1.9371f, 3.389f}, {0.0f, 0.9203f, -0.3911f}, 170.0f, 0.0f}};
    d.tandemSpread = 1.32f;
    if (d.paints.size() == 1) d.paints = {{0.071f, 0.192f, 0.373f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.17f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 18500.0f;
}
if (d.slug == "mcneilus-bueller-bridgemaster-mixer") { // stonebridge_mixer_10
    d.reworked = true; d.twoDoors = true;
    d.length = 10.3918f; d.width = 2.4642f; d.roofHeight = 2.907f; d.frontOverhang = 1.2858f; d.wheelbase = 6.05f; d.wheelRadius = 0.5251f;
    d.rearWheelRadius = 0.5252f; d.tyreWidth = 0.2867f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.06f; d.rearTrack = 1.81f; d.clearance = 0.08f;
    d.bumperFront = 0.3411f; d.bumperRear = 1.4207f; d.beltFront = 1.9552f; d.beltRear = 1.9752f; d.noseHeight = 1.8242f; d.cowlHeight = 2.0552f;
    d.deckHeight = 3.5271f; d.tailHeight = 1.9355f; d.windshieldBase = 2.0988f; d.roofFront = 2.3046f; d.roofBack = 8.8403f; d.backlightBase = 8.8903f;
    d.tumblehome = 0.7998f;
    d.driverHips = {0.5f, 1.7571f, 2.2601f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(-1.105f, 3.1521f, 1.5101f)};
    d.hinges = {{"door_front", {1.0321f, 1.9071f, 2.8287f}, {0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {0.0f, 0.6671f, 5.0001f}, {1.0f, 0.0f, -0.0f}, 38.0f, 0.0f}, {"steering", {0.5f, 1.9371f, 2.585f}, {0.0f, 0.9203f, -0.3911f}, 170.0f, 0.0f}};
    d.tandemSpread = 1.32f;
    if (d.paints.size() == 1) d.paints = {{0.059f, 0.227f, 0.42f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.17f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 13600.0f;
}
if (d.slug == "minato-pixel-660") { // pixel
    d.reworked = true; d.twoDoors = true;
    d.length = 3.2926f; d.width = 1.4542f; d.roofHeight = 1.1517f; d.frontOverhang = 0.5186f; d.wheelbase = 2.235f; d.wheelRadius = 0.2659f;
    d.rearWheelRadius = 0.2641f; d.tyreWidth = 0.1563f; d.rearTyreWidth = 0.1662f; d.frontTrack = 1.1371f; d.rearTrack = 1.1699f; d.clearance = 0.1314f;
    d.bumperFront = 0.1439f; d.bumperRear = 0.2739f; d.beltFront = 0.8301f; d.beltRear = 0.8501f; d.noseHeight = 0.5952f; d.cowlHeight = 0.856f;
    d.deckHeight = 0.9145f; d.tailHeight = 1.0018f; d.windshieldBase = 0.9275f; d.roofFront = 1.5157f; d.roofBack = 2.2671f; d.backlightBase = 2.5439f;
    d.tumblehome = 0.5734f;
    d.driverHips = {0.275f, 0.3599f, -0.1098f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.28f, 0.3099f, -1.6198f), glm::vec3(-0.28f, 0.3099f, -1.6198f)};
    d.hinges = {{"door_front", {0.6685f, 0.4999f, 0.5374f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.7786f, 0.7792f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.878f, -0.9518f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.275f, 0.6799f, 0.2802f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.949f, 0.784f, 0.039f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "minato-zephyr-r") { // zephyr
    d.reworked = true; d.twoDoors = true;
    d.length = 3.9307f; d.width = 1.8083f; d.roofHeight = 1.1627f; d.frontOverhang = 0.8061f; d.wheelbase = 2.31f; d.wheelRadius = 0.3082f;
    d.rearWheelRadius = 0.3082f; d.tyreWidth = 0.2071f; d.rearTyreWidth = 0.207f; d.frontTrack = 1.4274f; d.rearTrack = 1.505f; d.clearance = 0.1269f;
    d.bumperFront = 0.1339f; d.bumperRear = 0.2113f; d.beltFront = 1.0224f; d.beltRear = 1.0424f; d.noseHeight = 0.6023f; d.cowlHeight = 0.8782f;
    d.deckHeight = 0.4213f; d.tailHeight = 0.867f; d.windshieldBase = 1.2823f; d.roofFront = 1.8256f; d.roofBack = 2.1256f; d.backlightBase = 2.0653f;
    d.tumblehome = 0.6191f;
    d.driverHips = {0.34f, 0.3999f, -0.2158f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.44f, 0.3399f, -1.9358f), glm::vec3(-0.44f, 0.3399f, -1.9358f), glm::vec3(0.34f, 0.3399f, -1.9358f), glm::vec3(-0.34f, 0.3399f, -1.9358f)};
    d.hinges = {{"door_front", {0.8325f, 0.4999f, 0.5912f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8286f, 0.6851f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9021f, -1.1729f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.34f, 0.7299f, 0.3742f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.62f, 0.043f, 0.086f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 0.9842f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "mister-melty-soft-serve-step-van") { // melty
    d.reworked = true; d.twoDoors = true;
    d.length = 6.1312f; d.width = 2.2715f; d.roofHeight = 2.5112f; d.frontOverhang = 0.77f; d.wheelbase = 3.8f; d.wheelRadius = 0.3719f;
    d.rearWheelRadius = 0.3719f; d.tyreWidth = 0.2189f; d.rearTyreWidth = 0.2188f; d.frontTrack = 1.915f; d.rearTrack = 1.915f; d.clearance = 0.3295f;
    d.bumperFront = 0.3992f; d.bumperRear = 0.3194f; d.beltFront = 1.3834f; d.beltRear = 1.4034f; d.noseHeight = 1.1847f; d.cowlHeight = 1.3912f;
    d.deckHeight = 3.0213f; d.tailHeight = 2.3579f; d.windshieldBase = 0.4415f; d.roofFront = 0.7143f; d.roofBack = 2.0452f; d.backlightBase = 2.3952f;
    d.tumblehome = 0.9186f;
    d.driverHips = {0.44f, 1.2092f, 1.2955f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"hood", {-0.0f, 1.2109f, 2.7472f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3711f, -1.5044f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.44f, 1.4792f, 1.7556f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.969f, 0.941f, 0.875f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.5655f;
    d.physics.suspensionTravel = 0.15f;
    d.physics.maxSteerDegrees = 42.0f;
    d.physics.mass = 4900.0f;
}
if (d.slug == "montresca-volpe-hf4") { // volpe
    d.reworked = true; d.twoDoors = false;
    d.length = 3.8479f; d.width = 1.8893f; d.roofHeight = 1.3669f; d.frontOverhang = 0.7279f; d.wheelbase = 2.48f; d.wheelRadius = 0.3127f;
    d.rearWheelRadius = 0.3127f; d.tyreWidth = 0.2172f; d.rearTyreWidth = 0.2171f; d.frontTrack = 1.515f; d.rearTrack = 1.515f; d.clearance = 0.1443f;
    d.bumperFront = 0.1629f; d.bumperRear = 0.2949f; d.beltFront = 0.9472f; d.beltRear = 0.9672f; d.noseHeight = 0.7643f; d.cowlHeight = 0.9442f;
    d.deckHeight = 1.0414f; d.tailHeight = 0.9988f; d.windshieldBase = 1.0988f; d.roofFront = 1.6839f; d.roofBack = 3.4673f; d.backlightBase = 3.6862f;
    d.tumblehome = 0.6276f;
    d.driverHips = {0.332f, 0.5199f, 0.0561f}; d.hasRearSeat = true; d.rearSeatZ = -0.7239f;
    d.tailpipes = {glm::vec3(0.5f, 0.3349f, -1.9239f), glm::vec3(-0.5f, 0.3349f, -1.9239f)};
    d.hinges = {{"door_front", {0.8548f, 0.4999f, 0.7232f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.8309f, 0.4999f, -0.1569f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9059f, 0.7923f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.4615f, -1.3977f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.332f, 0.7999f, 0.4661f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.702f, 0.063f, 0.102f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.1561f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "nordlund-boreal-rs-estate") { // boreal
    d.reworked = true; d.twoDoors = false;
    d.length = 4.9842f; d.width = 2.056f; d.roofHeight = 1.4595f; d.frontOverhang = 0.9339f; d.wheelbase = 2.93f; d.wheelRadius = 0.3649f;
    d.rearWheelRadius = 0.3649f; d.tyreWidth = 0.2879f; d.rearTyreWidth = 0.2879f; d.frontTrack = 1.6126f; d.rearTrack = 1.625f; d.clearance = 0.1171f;
    d.bumperFront = 0.1389f; d.bumperRear = 0.3139f; d.beltFront = 1.0401f; d.beltRear = 1.0601f; d.noseHeight = 0.793f; d.cowlHeight = 1.038f;
    d.deckHeight = 1.0543f; d.tailHeight = 1.0236f; d.windshieldBase = 1.28f; d.roofFront = 2.019f; d.roofBack = 4.4488f; d.backlightBase = 4.7274f;
    d.tumblehome = 0.5685f;
    d.driverHips = {0.372f, 0.5099f, 0.2332f}; d.hasRearSeat = true; d.rearSeatZ = -0.6668f;
    d.tailpipes = {glm::vec3(0.6f, 0.3799f, -2.4468f), glm::vec3(-0.6f, 0.3799f, -2.4468f)};
    d.hinges = {{"door_front", {0.9563f, 0.4999f, 1.1305f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9399f, 0.4999f, 0.0602f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9693f, 1.1901f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.3629f, -1.8221f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.372f, 0.8499f, 0.8232f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.353f, 0.376f, 0.4f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5132f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "nordlund-kodiak-4x4") { // kodiak
    d.reworked = true; d.twoDoors = false;
    d.length = 4.6441f; d.width = 1.931f; d.roofHeight = 1.9382f; d.frontOverhang = 0.6618f; d.wheelbase = 2.89f; d.wheelRadius = 0.425f;
    d.rearWheelRadius = 0.425f; d.tyreWidth = 0.2844f; d.rearTyreWidth = 0.2844f; d.frontTrack = 1.475f; d.rearTrack = 1.475f; d.clearance = 0.2621f;
    d.bumperFront = 0.5662f; d.bumperRear = 0.6958f; d.beltFront = 1.287f; d.beltRear = 1.307f; d.noseHeight = 1.1771f; d.cowlHeight = 1.2724f;
    d.deckHeight = 1.5443f; d.tailHeight = 1.545f; d.windshieldBase = 1.1879f; d.roofFront = 1.4786f; d.roofBack = 4.2369f; d.backlightBase = 4.3295f;
    d.tumblehome = 0.7332f;
    d.driverHips = {0.35f, 0.9f, 0.3953f}; d.hasRearSeat = true; d.rearSeatZ = -0.5047f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {0.8851f, 0.5f, 1.1226f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.8833f, 0.5f, 0.1626f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.2303f, 1.163f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {-0.7098f, 0.945f, -2.0323f}, {0.0f, 1.0f, 0.0f}, 95.0f, 0.0f}, {"steering", {0.35f, 1.14f, 0.8353f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.29f, 0.31f, 0.22f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5353f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "oshgosh-next-gen-delay-vehicle") { // mailtruck
    d.reworked = true; d.twoDoors = true;
    d.length = 5.7916f; d.width = 2.2285f; d.roofHeight = 2.8706f; d.frontOverhang = 0.7959f; d.wheelbase = 3.5f; d.wheelRadius = 0.3719f;
    d.rearWheelRadius = 0.3719f; d.tyreWidth = 0.2189f; d.rearTyreWidth = 0.2188f; d.frontTrack = 1.915f; d.rearTrack = 1.915f; d.clearance = 0.2923f;
    d.bumperFront = 0.3489f; d.bumperRear = 0.2991f; d.beltFront = 1.2229f; d.beltRear = 1.2429f; d.noseHeight = 0.9706f; d.cowlHeight = 1.2392f;
    d.deckHeight = 2.7913f; d.tailHeight = 2.785f; d.windshieldBase = 0.8278f; d.roofFront = 1.3667f; d.roofBack = 5.6209f; d.backlightBase = 5.6709f;
    d.tumblehome = 0.8838f;
    d.driverHips = {-0.44f, 1.1392f, 1.0598f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"hood", {-0.0f, 1.0309f, 2.355f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.3711f, -1.4001f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {-0.44f, 1.3592f, 1.4999f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.957f, 0.961f, 0.961f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.4098f;
    d.physics.suspensionTravel = 0.15f;
    d.physics.maxSteerDegrees = 42.0f;
    d.physics.mass = 2750.0f;
}
if (d.slug == "pierced-arrogant-xt-pumper") { // vanguard
    d.reworked = true; d.twoDoors = false;
    d.length = 10.0536f; d.width = 2.47f; d.roofHeight = 2.7648f; d.frontOverhang = 2.35f; d.wheelbase = 5.1f; d.wheelRadius = 0.5377f;
    d.rearWheelRadius = 0.5217f; d.tyreWidth = 0.3013f; d.rearTyreWidth = 0.0f; d.frontTrack = 2.06f; d.rearTrack = 2.11f; d.clearance = 0.1557f;
    d.bumperFront = 0.585f; d.bumperRear = 0.4735f; d.beltFront = 1.7045f; d.beltRear = 1.7245f; d.noseHeight = 0.906f; d.cowlHeight = 1.819f;
    d.deckHeight = 2.6972f; d.tailHeight = 1.3486f; d.windshieldBase = 0.6363f; d.roofFront = 1.154f; d.roofBack = 1.6991f; d.backlightBase = 2.0491f;
    d.tumblehome = 0.9106f;
    d.driverHips = {0.66f, 1.53f, 3.3768f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {1.1679f, 1.35f, 4.225f}, {0.0f, -1.0f, 0.0f}, 72.0f, 0.0f}, {"door_rear", {1.175f, 1.35f, 2.0022f}, {0.0f, -1.0f, 0.0f}, 72.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.5217f, -2.4232f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"part_axle_solid_front", {-0.0f, 0.5377f, 2.6768f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.66f, 1.64f, 3.7768f}, {0.0f, 0.4067f, -0.9135f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.659f, 0.055f, 0.071f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 2.5768f;
    d.physics.suspensionTravel = 0.14f;
    d.physics.maxSteerDegrees = 42.0f;
    d.physics.mass = 17200.0f;
}
if (d.slug == "porch-912-carrion") { // kestrel
    d.reworked = true; d.twoDoors = true;
    d.length = 4.5304f; d.width = 1.816f; d.roofHeight = 1.3053f; d.frontOverhang = 0.9329f; d.wheelbase = 2.45f; d.wheelRadius = 0.3353f;
    d.rearWheelRadius = 0.3573f; d.tyreWidth = 0.2374f; d.rearTyreWidth = 0.298f; d.frontTrack = 1.493f; d.rearTrack = 1.493f; d.clearance = 0.1105f;
    d.bumperFront = 0.1319f; d.bumperRear = 0.2455f; d.beltFront = 0.9443f; d.beltRear = 0.9643f; d.noseHeight = 0.6334f; d.cowlHeight = 0.9133f;
    d.deckHeight = 1.0386f; d.tailHeight = 0.8419f; d.windshieldBase = 1.2039f; d.roofFront = 1.9234f; d.roofBack = 2.9286f; d.backlightBase = 3.6465f;
    d.tumblehome = 0.5758f;
    d.driverHips = {0.385f, 0.3379f, -0.1177f}; d.hasRearSeat = true; d.rearSeatZ = -0.7377f;
    d.tailpipes = {glm::vec3(0.485f, 0.2999f, -2.1377f), glm::vec3(-0.485f, 0.2999f, -2.1377f)};
    d.hinges = {{"door_front", {0.8944f, 0.4999f, 0.821f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.0132f, 1.0425f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.0669f, -1.4796f}, {1.0f, 0.0f, 0.0f}, 62.0f, 0.0f}, {"steering", {0.385f, 0.7579f, 0.5623f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.122f, 0.353f, 0.29f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.suspensionTravel = 0.124f;
    d.physics.maxSteerDegrees = 31.0f;
    d.physics.mass = 1515.0f;
}
if (d.slug == "redfield-coyle-32") { // coyle32
    d.reworked = true; d.twoDoors = true;
    d.length = 3.4526f; d.width = 1.6851f; d.roofHeight = 1.3576f; d.frontOverhang = 0.2972f; d.wheelbase = 2.69f; d.wheelRadius = 0.3257f;
    d.rearWheelRadius = 0.3957f; d.tyreWidth = 0.1763f; d.rearTyreWidth = 0.2746f; d.frontTrack = 1.44f; d.rearTrack = 1.6f; d.clearance = 0.1701f;
    d.bumperFront = 0.3665f; d.bumperRear = 0.3749f; d.beltFront = 1.0776f; d.beltRear = 1.0976f; d.noseHeight = 1.0379f; d.cowlHeight = 1.0958f;
    d.deckHeight = 1.1043f; d.tailHeight = 0.8932f; d.windshieldBase = 1.129f; d.roofFront = 1.2144f; d.roofBack = 2.2923f; d.backlightBase = 2.4303f;
    d.tumblehome = 0.639f;
    d.driverHips = {0.245f, 0.66f, -0.1559f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {0.7605f, 0.5f, 0.5525f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"trunk", {0.0f, 1.0352f, -0.8917f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.245f, 0.96f, 0.2041f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.027f, 0.031f, 0.039f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.1041f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "redfield-dustwolf-r") { // dustwolf
    d.reworked = true; d.twoDoors = false;
    d.length = 5.6046f; d.width = 2.3253f; d.roofHeight = 1.9666f; d.frontOverhang = 0.8857f; d.wheelbase = 3.69f; d.wheelRadius = 0.4399f;
    d.rearWheelRadius = 0.4399f; d.tyreWidth = 0.3238f; d.rearTyreWidth = 0.3238f; d.frontTrack = 1.815f; d.rearTrack = 1.815f; d.clearance = 0.2975f;
    d.bumperFront = 0.5379f; d.bumperRear = 0.64f; d.beltFront = 1.3826f; d.beltRear = 1.4026f; d.noseHeight = 1.2349f; d.cowlHeight = 1.3934f;
    d.deckHeight = 1.4186f; d.tailHeight = 1.415f; d.windshieldBase = 1.2714f; d.roofFront = 1.9251f; d.roofBack = 3.4603f; d.backlightBase = 3.5745f;
    d.tumblehome = 0.5808f;
    d.driverHips = {0.404f, 0.92f, 0.5916f}; d.hasRearSeat = true; d.rearSeatZ = -0.3084f;
    d.tailpipes = {glm::vec3(0.7f, 0.555f, -2.6784f), glm::vec3(-0.7f, 0.555f, -2.6784f)};
    d.hinges = {{"door_front", {1.1179f, 0.5f, 1.4787f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {1.0039f, 0.5f, 0.3986f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.3557f, 1.53f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.949f, -2.727f}, {-1.0f, 0.0f, 0.0f}, 90.0f, 0.0f}, {"steering", {0.42f, 1.24f, 1.1216f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.769f, 0.314f, 0.047f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.9316f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "redfield-mustero-68") { // mustero68
    d.reworked = true; d.twoDoors = true;
    d.length = 4.6888f; d.width = 1.8716f; d.roofHeight = 1.3082f; d.frontOverhang = 0.892f; d.wheelbase = 2.74f; d.wheelRadius = 0.3389f;
    d.rearWheelRadius = 0.3569f; d.tyreWidth = 0.245f; d.rearTyreWidth = 0.2844f; d.frontTrack = 1.4863f; d.rearTrack = 1.505f; d.clearance = 0.1757f;
    d.bumperFront = 0.3675f; d.bumperRear = 0.298f; d.beltFront = 0.9606f; d.beltRear = 0.9806f; d.noseHeight = 0.7988f; d.cowlHeight = 0.9369f;
    d.deckHeight = 0.9402f; d.tailHeight = 0.9382f; d.windshieldBase = 1.4728f; d.roofFront = 2.1014f; d.roofBack = 3.2725f; d.backlightBase = 4.5556f;
    d.tumblehome = 0.6498f;
    d.driverHips = {0.358f, 0.48f, -0.1376f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.58f, 0.34f, -2.2576f), glm::vec3(-0.58f, 0.34f, -2.2576f)};
    d.hinges = {{"door_front", {0.9035f, 0.5f, 0.8293f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.9005f, 0.8589f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9829f, -1.9423f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.358f, 0.815f, 0.4524f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.059f, 0.2f, 0.141f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.2024f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "redfield-stormhawk-66") { // stormhawk
    d.reworked = true; d.twoDoors = true;
    d.length = 3.9714f; d.width = 1.8474f; d.roofHeight = 1.0284f; d.frontOverhang = 0.8427f; d.wheelbase = 2.413f; d.wheelRadius = 0.3315f;
    d.rearWheelRadius = 0.3583f; d.tyreWidth = 0.2351f; d.rearTyreWidth = 0.3041f; d.frontTrack = 1.429f; d.rearTrack = 1.4568f; d.clearance = 0.107f;
    d.bumperFront = 0.135f; d.bumperRear = 0.3488f; d.beltFront = 0.8031f; d.beltRear = 0.8231f; d.noseHeight = 0.504f; d.cowlHeight = 0.7947f;
    d.deckHeight = 0.8546f; d.tailHeight = 0.8586f; d.windshieldBase = 1.1301f; d.roofFront = 1.7226f; d.roofBack = 2.6799f; d.backlightBase = 3.2766f;
    d.tumblehome = 0.5989f;
    d.driverHips = {0.33f, 0.31f, -0.1235f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.07f, 0.6f, -1.9435f), glm::vec3(-0.07f, 0.6f, -1.9435f), glm::vec3(0.17f, 0.6f, -1.9435f), glm::vec3(-0.17f, 0.6f, -1.9435f)};
    d.hinges = {{"door_front", {0.8763f, 0.5f, 0.6638f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8107f, 0.9695f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9907f, -0.5747f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.33f, 0.6f, 0.3365f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.416f, 0.659f, 0.816f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "regent-sovereign-2018") { // regent
    d.reworked = true; d.twoDoors = false;
    d.length = 5.6377f; d.width = 2.047f; d.roofHeight = 1.6445f; d.frontOverhang = 0.7703f; d.wheelbase = 3.55f; d.wheelRadius = 0.3942f;
    d.rearWheelRadius = 0.3934f; d.tyreWidth = 0.2576f; d.rearTyreWidth = 0.2878f; d.frontTrack = 1.6361f; d.rearTrack = 1.645f; d.clearance = 0.1576f;
    d.bumperFront = 0.2229f; d.bumperRear = 0.3199f; d.beltFront = 1.1614f; d.beltRear = 1.1814f; d.noseHeight = 1.0364f; d.cowlHeight = 1.1525f;
    d.deckHeight = 1.1945f; d.tailHeight = 0.9421f; d.windshieldBase = 1.4161f; d.roofFront = 2.0637f; d.roofBack = 4.0956f; d.backlightBase = 4.5135f;
    d.tumblehome = 0.6107f;
    d.driverHips = {0.394f, 0.6599f, 0.3335f}; d.hasRearSeat = true; d.rearSeatZ = -0.8265f;
    d.tailpipes = {glm::vec3(0.6f, 0.3599f, -2.7865f), glm::vec3(-0.6f, 0.3599f, -2.7865f)};
    d.hinges = {{"door_front", {0.9886f, 0.4999f, 1.3004f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9881f, 0.4999f, 0.1608f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.1197f, 1.3745f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.0762f, -1.8966f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.394f, 0.9899f, 0.9236f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.043f, 0.047f, 0.071f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.8935f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "regent-sovereign") { // regent
    d.reworked = true; d.twoDoors = false;
    d.length = 5.6339f; d.width = 2.008f; d.roofHeight = 1.5742f; d.frontOverhang = 1.0109f; d.wheelbase = 3.277f; d.wheelRadius = 0.368f;
    d.rearWheelRadius = 0.368f; d.tyreWidth = 0.2036f; d.rearTyreWidth = 0.2036f; d.frontTrack = 1.573f; d.rearTrack = 1.605f; d.clearance = 0.1512f;
    d.bumperFront = 0.3804f; d.bumperRear = 0.37f; d.beltFront = 1.0164f; d.beltRear = 1.0364f; d.noseHeight = 0.5579f; d.cowlHeight = 1.1777f;
    d.deckHeight = 1.0395f; d.tailHeight = 0.8342f; d.windshieldBase = 1.9437f; d.roofFront = 2.3497f; d.roofBack = 3.4249f; d.backlightBase = 4.4721f;
    d.tumblehome = 0.5872f;
    d.driverHips = {0.4f, 0.6f, -0.269f}; d.hasRearSeat = true; d.rearSeatZ = -1.159f;
    d.tailpipes = {glm::vec3(0.505f, 0.282f, -2.6825f)};
    d.hinges = {{"door_front", {0.9939f, 0.5f, 0.63f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {1.0008f, 0.5f, -0.4176f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.2335f, 0.8745f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.1425f, -1.7424f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"part_axle_solid", {0.0f, 0.368f, -1.471f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.0f}, {"steering", {0.4f, 0.93f, 0.2775f}, {-0.0f, 0.3939f, -0.9191f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.063f, 0.125f, 0.235f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4275f;
    d.physics.suspensionTravel = 0.155f;
    d.physics.maxSteerDegrees = 34.0f;
    d.physics.mass = 2000.0f;
}
if (d.slug == "serafino-v12") { // serafino
    d.reworked = true; d.twoDoors = true;
    d.length = 4.5177f; d.width = 2.0511f; d.roofHeight = 1.1703f; d.frontOverhang = 0.8311f; d.wheelbase = 2.795f; d.wheelRadius = 0.3335f;
    d.rearWheelRadius = 0.3672f; d.tyreWidth = 0.2677f; d.rearTyreWidth = 0.3384f; d.frontTrack = 1.5873f; d.rearTrack = 1.6345f; d.clearance = 0.0948f;
    d.bumperFront = 0.1079f; d.bumperRear = 0.3391f; d.beltFront = 0.8849f; d.beltRear = 0.9049f; d.noseHeight = 0.567f; d.cowlHeight = 0.8857f;
    d.deckHeight = 0.974f; d.tailHeight = 0.851f; d.windshieldBase = 1.1594f; d.roofFront = 1.8801f; d.roofBack = 2.8394f; d.backlightBase = 3.6473f;
    d.tumblehome = 0.5906f;
    d.driverHips = {0.368f, 0.3699f, 0.0703f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.055f, 0.5499f, -2.2097f), glm::vec3(-0.055f, 0.5499f, -2.2097f), glm::vec3(0.165f, 0.5499f, -2.2097f), glm::vec3(-0.165f, 0.5499f, -2.2097f)};
    d.hinges = {{"door_front", {0.9489f, 0.4999f, 0.8977f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8272f, 1.2206f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.1622f, -0.4436f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.368f, 0.7099f, 0.6603f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.231f, 0.247f, 0.271f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "tezla-model-ex") { // arc
    d.reworked = true; d.twoDoors = false;
    d.length = 4.7147f; d.width = 1.852f; d.roofHeight = 1.4398f; d.frontOverhang = 0.8348f; d.wheelbase = 2.88f; d.wheelRadius = 0.3344f;
    d.rearWheelRadius = 0.3344f; d.tyreWidth = 0.2351f; d.rearTyreWidth = 0.2351f; d.frontTrack = 1.543f; d.rearTrack = 1.547f; d.clearance = 0.1359f;
    d.bumperFront = 0.1699f; d.bumperRear = 0.3049f; d.beltFront = 1.0208f; d.beltRear = 1.0408f; d.noseHeight = 0.7881f; d.cowlHeight = 1.0249f;
    d.deckHeight = 1.1456f; d.tailHeight = 1.1163f; d.windshieldBase = 1.1656f; d.roofFront = 1.8924f; d.roofBack = 3.4754f; d.backlightBase = 4.1033f;
    d.tumblehome = 0.6342f;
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
    d.length = 4.8811f; d.width = 1.836f; d.roofHeight = 1.4416f; d.frontOverhang = 0.9693f; d.wheelbase = 2.83f; d.wheelRadius = 0.3342f;
    d.rearWheelRadius = 0.3342f; d.tyreWidth = 0.2154f; d.rearTyreWidth = 0.2154f; d.frontTrack = 1.541f; d.rearTrack = 1.551f; d.clearance = 0.1395f;
    d.bumperFront = 0.1719f; d.bumperRear = 0.3119f; d.beltFront = 1.0285f; d.beltRear = 1.0485f; d.noseHeight = 0.7643f; d.cowlHeight = 1.0238f;
    d.deckHeight = 1.1263f; d.tailHeight = 1.1149f; d.windshieldBase = 1.1454f; d.roofFront = 1.8624f; d.roofBack = 3.5348f; d.backlightBase = 4.1428f;
    d.tumblehome = 0.6434f;
    d.driverHips = {0.37f, 0.4749f, -0.0138f}; d.hasRearSeat = true; d.rearSeatZ = -0.8938f;
    d.tailpipes = {glm::vec3(0.56f, 0.3499f, -2.3788f), glm::vec3(-0.56f, 0.3499f, -2.3788f)};
    d.hinges = {{"door_front", {0.9232f, 0.4999f, 1.0555f}, {-0.0f, -1.0f, -0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9164f, 0.4999f, -0.0373f}, {-0.0f, -1.0f, -0.0f}, 66.0f, 0.0f}, {"hood", {-0.0f, 1.122f, 1.2326f}, {-1.0f, -0.0f, -0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.2159f, -1.7621f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.37f, 0.8949f, 0.6662f}, {-0.0f, 0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.435f, 0.522f, 0.584f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.6312f;
    d.physics.suspensionTravel = 0.125f;
    d.physics.maxSteerDegrees = 32.0f;
    d.physics.mass = 1520.0f;
}
if (d.slug == "valdoro-cuneo-512") { // cuneo
    d.reworked = true; d.twoDoors = true;
    d.length = 4.1591f; d.width = 2.0465f; d.roofHeight = 1.202f; d.frontOverhang = 0.8827f; d.wheelbase = 2.45f; d.wheelRadius = 0.3157f;
    d.rearWheelRadius = 0.3113f; d.tyreWidth = 0.2253f; d.rearTyreWidth = 0.3435f; d.frontTrack = 1.577f; d.rearTrack = 1.615f; d.clearance = 0.1107f;
    d.bumperFront = 0.144f; d.bumperRear = 0.299f; d.beltFront = 0.8254f; d.beltRear = 0.8454f; d.noseHeight = 0.4486f; d.cowlHeight = 0.7723f;
    d.deckHeight = 0.9794f; d.tailHeight = 1.1689f; d.windshieldBase = 1.0884f; d.roofFront = 1.8034f; d.roofBack = 2.5976f; d.backlightBase = 2.8771f;
    d.tumblehome = 0.7945f;
    d.driverHips = {0.372f, 0.35f, -0.0481f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.14f, 0.335f, -2.0181f), glm::vec3(-0.14f, 0.335f, -2.0181f), glm::vec3(0.24f, 0.335f, -2.0181f), glm::vec3(-0.24f, 0.335f, -2.0181f)};
    d.hinges = {{"door_front", {0.9311f, 0.5f, 0.7792f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.7314f, 1.0791f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 0.9749f, -0.8808f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.37f, 0.65f, 0.4119f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.957f, 0.957f, 0.941f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "valdoro-kestrel-v10") { // kestrel
    d.reworked = true; d.twoDoors = true;
    d.length = 4.419f; d.width = 2.0107f; d.roofHeight = 1.1672f; d.frontOverhang = 0.9601f; d.wheelbase = 2.62f; d.wheelRadius = 0.3275f;
    d.rearWheelRadius = 0.3455f; d.tyreWidth = 0.2499f; d.rearTyreWidth = 0.308f; d.frontTrack = 1.5423f; d.rearTrack = 1.605f; d.clearance = 0.0943f;
    d.bumperFront = 0.1079f; d.bumperRear = 0.3232f; d.beltFront = 0.8876f; d.beltRear = 0.9076f; d.noseHeight = 0.4873f; d.cowlHeight = 0.8873f;
    d.deckHeight = 1.0374f; d.tailHeight = 0.8764f; d.windshieldBase = 1.3634f; d.roofFront = 2.0806f; d.roofBack = 2.8508f; d.backlightBase = 3.339f;
    d.tumblehome = 0.6447f;
    d.driverHips = {0.372f, 0.3699f, -0.0806f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {glm::vec3(0.1f, 0.5799f, -2.1806f), glm::vec3(-0.1f, 0.5799f, -2.1806f)};
    d.hinges = {{"door_front", {0.9593f, 0.4999f, 0.7067f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8202f, 1.009f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.1623f, -0.5342f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.372f, 0.7099f, 0.5094f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.784f, 0.878f, 0.063f}}; // (a livery's own colour; the rest are sold in several)
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "valdoro-tauron-sv") { // tauron
    d.reworked = true; d.twoDoors = false;
    d.length = 4.9966f; d.width = 2.1107f; d.roofHeight = 1.6309f; d.frontOverhang = 0.9262f; d.wheelbase = 3.0f; d.wheelRadius = 0.3934f;
    d.rearWheelRadius = 0.3932f; d.tyreWidth = 0.2879f; d.rearTyreWidth = 0.3282f; d.frontTrack = 1.6594f; d.rearTrack = 1.645f; d.clearance = 0.2001f;
    d.bumperFront = 0.2179f; d.bumperRear = 0.4097f; d.beltFront = 1.1631f; d.beltRear = 1.1831f; d.noseHeight = 0.877f; d.cowlHeight = 1.141f;
    d.deckHeight = 1.1883f; d.tailHeight = 1.1324f; d.windshieldBase = 1.2571f; d.roofFront = 2.006f; d.roofBack = 4.0166f; d.backlightBase = 4.6346f;
    d.tumblehome = 0.5612f;
    d.driverHips = {0.386f, 0.6799f, 0.2721f}; d.hasRearSeat = true; d.rearSeatZ = -0.6479f;
    d.tailpipes = {glm::vec3(0.6f, 0.4999f, -2.4579f), glm::vec3(-0.6f, 0.4999f, -2.4579f), glm::vec3(0.46f, 0.4999f, -2.4579f), glm::vec3(-0.46f, 0.4999f, -2.4579f)};
    d.hinges = {{"door_front", {0.9928f, 0.4999f, 1.1195f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"door_rear", {0.9875f, 0.4999f, 0.0995f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 1.098f, 1.2093f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.6412f, -1.3832f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.386f, 1.0149f, 0.8621f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.847f, 0.604f, 0.031f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.5521f;
    d.physics.maxSteerDegrees = 30.0f;
}
if (d.slug == "voltra-e-one") { // voltra
    d.reworked = true; d.twoDoors = true;
    d.length = 4.6338f; d.width = 2.0257f; d.roofHeight = 1.2089f; d.frontOverhang = 0.9463f; d.wheelbase = 2.745f; d.wheelRadius = 0.3503f;
    d.rearWheelRadius = 0.3643f; d.tyreWidth = 0.2778f; d.rearTyreWidth = 0.3181f; d.frontTrack = 1.5227f; d.rearTrack = 1.625f; d.clearance = 0.0914f;
    d.bumperFront = 0.1079f; d.bumperRear = 0.3419f; d.beltFront = 0.9104f; d.beltRear = 0.9304f; d.noseHeight = 0.5519f; d.cowlHeight = 0.9066f;
    d.deckHeight = 0.9852f; d.tailHeight = 0.9913f; d.windshieldBase = 1.2597f; d.roofFront = 2.0419f; d.roofBack = 4.5808f; d.backlightBase = 4.6308f;
    d.tumblehome = 0.6433f;
    d.driverHips = {0.376f, 0.3799f, 0.0181f}; d.hasRearSeat = false; d.rearSeatZ = 0.0f;
    d.tailpipes = {};
    d.hinges = {{"door_front", {0.9794f, 0.4999f, 0.8655f}, {0.0f, -1.0f, 0.0f}, 68.0f, 0.0f}, {"hood", {-0.0f, 0.8286f, 1.1675f}, {-1.0f, 0.0f, 0.0f}, 55.0f, 0.0f}, {"trunk", {0.0f, 1.0049f, -1.4934f}, {1.0f, 0.0f, 0.0f}, 65.0f, 0.0f}, {"steering", {0.376f, 0.7199f, 0.6081f}, {-0.0f, -0.4067f, -0.9136f}, 170.0f, 0.0f}};
    if (d.paints.size() == 1) d.paints = {{0.039f, 0.561f, 0.541f}}; // (a livery's own colour; the rest are sold in several)
    d.engineZ = 1.4181f;
    d.physics.maxSteerDegrees = 30.0f;
}
