// Written by tools/cars/oneoffs/catalogue.py: edit the specs there, not here.
    { // The Widowmaker (1961)
        CarDesign d;
        d.make = "Holloway Coachworks"; d.model = "The Widowmaker"; d.slug = "holloway-coachworks-the-widowmaker"; d.year = 1961; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.36f; d.width = 1.67f; d.roofHeight = 1.27f; d.frontOverhang = 0.86f; d.wheelbase = 2.4f;
        d.wheelRadius = 0.33f; d.tyreWidth = 0.185f; d.rimRadius = 0.203f; d.frontTrack = 1.394f; d.rearTrack = 1.387f; d.rearWheelRadius = 0.33f;
        d.clearance = 0.13f; d.bumperFront = 0.2741f; d.bumperRear = 0.2935f; d.beltFront = 0.797f; d.beltRear = 0.8f;
        d.noseHeight = 0.6344f; d.cowlHeight = 0.8818f; d.deckHeight = 0.808f; d.tailHeight = 0.7738f;
        d.windshieldBase = 1.8f; d.roofFront = 2.34f; d.roofBack = 2.92f; d.backlightBase = 4.0f; d.tumblehome = 0.7594f;
        d.paints = {glm::vec3(0.0784f, 0.0863f, 0.102f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.33f, 0.4f, -0.32f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.42f, 0.2f, -2.16f), glm::vec3(-0.42f, 0.2f, -2.16f)};
        d.hinges = {{"door", {0.783f, 0.6f, 0.3217f}, {0.0f, -1.0f, 0.0f}, 62.0f}, {"hood", {0.0f, 0.7139f, 2.1403f}, {1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8052f, -1.8481f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.33f, 0.8f, 0.02f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1270.0f; d.physics.engineTorque = 392.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 7200.0f; d.physics.shiftUpRpm = 6700.0f; d.physics.shiftDownRpm = 3600.0f;
        d.physics.finalDrive = 3.55f; d.physics.gearRatios = {2.92f, 1.77f, 1.29f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.44f; d.physics.centerOfMassForward = -0.02f; d.physics.frontSpringHz = 1.55f; d.physics.rearSpringHz = 1.65f; d.physics.brakeTorque = 2100.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 1.75f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.9f;
        d.physics.suspensionTravel = 0.143f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Lakefront Special (1957)
        CarDesign d;
        d.make = "Kessick Motor Works"; d.model = "Lakefront Special"; d.slug = "kessick-motor-works-lakefront-special"; d.year = 1957; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.49f; d.width = 1.99f; d.roofHeight = 1.41f; d.frontOverhang = 0.93f; d.wheelbase = 3.2f;
        d.wheelRadius = 0.352f; d.tyreWidth = 0.2f; d.rimRadius = 0.205f; d.frontTrack = 1.55f; d.rearTrack = 1.55f; d.rearWheelRadius = 0.352f;
        d.clearance = 0.15f; d.bumperFront = 0.34f; d.bumperRear = 0.3785f; d.beltFront = 0.8998f; d.beltRear = 0.9194f;
        d.noseHeight = 0.8031f; d.cowlHeight = 0.9204f; d.deckHeight = 0.9216f; d.tailHeight = 0.7682f;
        d.windshieldBase = 1.72f; d.roofFront = 2.16f; d.roofBack = 3.9f; d.backlightBase = 4.42f; d.tumblehome = 0.7687f;
        d.paints = {glm::vec3(0.5608f, 0.7686f, 0.7882f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.5f, 0.05f}; d.rearSeatZ = -0.85f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.62f, 0.29f, -2.725f), glm::vec3(-0.62f, 0.29f, -2.725f)};
        d.hinges = {{"door_front", {0.9973f, 0.6f, 0.8267f}, {0.2683f, -0.8944f, -0.3578f}, 62.0f}, {"door_rear", {0.9969f, 0.6f, -1.0618f}, {0.0244f, 0.9997f, 0.0f}, 62.0f}, {"hood", {0.0f, 0.936f, 0.854f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9248f, -1.4873f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.9f, 0.44f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2380.0f; d.physics.engineTorque = 550.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 3.36f; d.physics.gearRatios = {3.97f, 2.55f, 1.55f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.58f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.05f; d.physics.rearSpringHz = 1.1f; d.physics.brakeTorque = 2500.0f;
        d.physics.dragCoefficient = 0.48f; d.physics.frontalArea = 2.55f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.275f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Ward Boss (1955)
        CarDesign d;
        d.make = "Calloway"; d.model = "The Ward Boss"; d.slug = "calloway-the-ward-boss"; d.year = 1955; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.52f; d.width = 1.98f; d.roofHeight = 1.58f; d.frontOverhang = 0.9f; d.wheelbase = 3.23f;
        d.wheelRadius = 0.362f; d.tyreWidth = 0.195f; d.rimRadius = 0.2f; d.frontTrack = 1.52f; d.rearTrack = 1.53f; d.rearWheelRadius = 0.362f;
        d.clearance = 0.18f; d.bumperFront = 0.36f; d.bumperRear = 0.4f; d.beltFront = 0.9848f; d.beltRear = 0.9649f;
        d.noseHeight = 0.82f; d.cowlHeight = 1.0596f; d.deckHeight = 1.0364f; d.tailHeight = 0.8067f;
        d.windshieldBase = 1.9f; d.roofFront = 2.28f; d.roofBack = 3.74f; d.backlightBase = 4.3f; d.tumblehome = 0.8f;
        d.paints = {glm::vec3(0.1843f, 0.2314f, 0.1647f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.38f, 0.56f, -0.02f}; d.rearSeatZ = -0.9f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.3f, -2.74f), glm::vec3(-0.5f, 0.3f, -2.74f)};
        d.hinges = {{"door_front", {0.985f, 0.6f, 0.7417f}, {-0.0797f, -0.9968f, -0.0f}, 62.0f}, {"door_rear", {0.9885f, 0.6f, -0.3183f}, {-0.1455f, -0.9701f, 0.194f}, 62.0f}, {"hood", {0.0f, 1.0635f, 0.8485f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 1.0275f, -1.62f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 1.0f, 0.32f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2090.0f; d.physics.engineTorque = 480.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4500.0f; d.physics.shiftUpRpm = 4100.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 3.55f; d.physics.gearRatios = {3.82f, 2.63f, 1.45f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.62f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.05f; d.physics.rearSpringHz = 1.1f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.5f; d.physics.frontalArea = 2.65f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.265f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Gilt Coast Cabriolet (1959)
        CarDesign d;
        d.make = "Calloway"; d.model = "Gilt Coast Cabriolet"; d.slug = "calloway-gilt-coast-cabriolet"; d.year = 1959; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.7f; d.width = 2.05f; d.roofHeight = 1.38f; d.frontOverhang = 0.92f; d.wheelbase = 3.3f;
        d.wheelRadius = 0.352f; d.tyreWidth = 0.205f; d.rimRadius = 0.202f; d.frontTrack = 1.55f; d.rearTrack = 1.55f; d.rearWheelRadius = 0.352f;
        d.clearance = 0.15f; d.bumperFront = 0.33f; d.bumperRear = 0.36f; d.beltFront = 0.875f; d.beltRear = 0.8866f;
        d.noseHeight = 0.7919f; d.cowlHeight = 0.8885f; d.deckHeight = 0.8866f; d.tailHeight = 0.7436f;
        d.windshieldBase = 1.86f; d.roofFront = 2.3f; d.roofBack = 3.6f; d.backlightBase = 4.05f; d.tumblehome = 0.825f;
        d.paints = {glm::vec3(0.7882f, 0.6314f, 0.2902f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.39f, 0.49f, -0.1f}; d.rearSeatZ = -0.98f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.62f, 0.28f, -2.83f), glm::vec3(-0.62f, 0.28f, -2.83f)};
        d.hinges = {{"door", {1.0316f, 0.6f, 0.8317f}, {0.1483f, -0.9889f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.9057f, 0.8391f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8879f, -1.4623f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.87f, 0.36f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2290.0f; d.physics.engineTorque = 583.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 2.94f; d.physics.gearRatios = {3.97f, 2.55f, 1.55f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.55f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.05f; d.physics.rearSpringHz = 1.1f; d.physics.brakeTorque = 2500.0f;
        d.physics.dragCoefficient = 0.5f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.275f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Magnificent (1953)
        CarDesign d;
        d.make = "Packwood"; d.model = "The Magnificent"; d.slug = "packwood-the-magnificent"; d.year = 1953; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.6f; d.width = 2.03f; d.roofHeight = 1.49f; d.frontOverhang = 0.95f; d.wheelbase = 3.2f;
        d.wheelRadius = 0.362f; d.tyreWidth = 0.2f; d.rimRadius = 0.2f; d.frontTrack = 1.5f; d.rearTrack = 1.6f; d.rearWheelRadius = 0.362f;
        d.clearance = 0.18f; d.bumperFront = 0.36f; d.bumperRear = 0.4f; d.beltFront = 0.9523f; d.beltRear = 0.9593f;
        d.noseHeight = 0.84f; d.cowlHeight = 1.035f; d.deckHeight = 0.9919f; d.tailHeight = 0.7674f;
        d.windshieldBase = 2.02f; d.roofFront = 2.36f; d.roofBack = 3.9f; d.backlightBase = 4.35f; d.tumblehome = 0.8684f;
        d.paints = {glm::vec3(0.5451f, 0.1176f, 0.1765f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.38f, 0.56f, -0.05f}; d.rearSeatZ = -1.12f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.3f, -2.78f), glm::vec3(-0.5f, 0.3f, -2.78f)};
        d.hinges = {{"door_front", {0.9732f, 0.6f, 0.6817f}, {0.2873f, -0.9578f, -0.0f}, 62.0f}, {"door_rear", {1.0479f, 0.6f, -0.9697f}, {-0.3855f, 0.8567f, -0.3427f}, 62.0f}, {"hood", {0.0f, 1.039f, 0.7889f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9458f, -1.9024f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.98f, 0.28f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2250.0f; d.physics.engineTorque = 447.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4500.0f; d.physics.shiftUpRpm = 4100.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 3.54f; d.physics.gearRatios = {3.82f, 2.63f, 1.45f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.58f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.05f; d.physics.rearSpringHz = 1.1f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.52f; d.physics.frontalArea = 2.5f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.265f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Night Mayor (1968)
        CarDesign d;
        d.make = "Halden Special Vehicles"; d.model = "The Night Mayor"; d.slug = "halden-special-vehicles-the-night-mayor"; d.year = 1968; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.42f; d.width = 1.99f; d.roofHeight = 1.41f; d.frontOverhang = 0.94f; d.wheelbase = 3.12f;
        d.wheelRadius = 0.358f; d.tyreWidth = 0.235f; d.rimRadius = 0.2f; d.frontTrack = 1.56f; d.rearTrack = 1.56f; d.rearWheelRadius = 0.358f;
        d.clearance = 0.15f; d.bumperFront = 0.3325f; d.bumperRear = 0.3548f; d.beltFront = 0.8646f; d.beltRear = 0.9281f;
        d.noseHeight = 0.7769f; d.cowlHeight = 0.916f; d.deckHeight = 0.9281f; d.tailHeight = 0.8478f;
        d.windshieldBase = 1.78f; d.roofFront = 2.4f; d.roofBack = 3.76f; d.backlightBase = 4.4f; d.tumblehome = 0.75f;
        d.paints = {glm::vec3(0.1059f, 0.1059f, 0.1137f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.49f, -0.02f}; d.rearSeatZ = -0.92f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.58f, 0.26f, -2.69f), glm::vec3(-0.58f, 0.26f, -2.69f)};
        d.hinges = {{"door_front", {0.9799f, 0.6f, 0.7325f}, {-0.0023f, -1.0f, -0.0f}, 62.0f}, {"door_rear", {1.0007f, 0.6f, -0.3284f}, {-0.0078f, -1.0f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.935f, 0.8991f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9312f, -1.5207f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.39f, 0.885f, 0.3f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2420.0f; d.physics.engineTorque = 650.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 5200.0f; d.physics.shiftUpRpm = 4800.0f; d.physics.shiftDownRpm = 1900.0f;
        d.physics.finalDrive = 2.94f; d.physics.gearRatios = {2.48f, 1.48f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.58f; d.physics.centerOfMassForward = 0.12f; d.physics.frontSpringHz = 1.3f; d.physics.rearSpringHz = 1.35f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.47f; d.physics.frontalArea = 2.4f; d.physics.frontGrip = 0.9f; d.physics.rearGrip = 0.9f;
        d.physics.suspensionTravel = 0.207f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Hustle Street Hustler (1976)
        CarDesign d;
        d.make = "Halden"; d.model = "Hustle Street Hustler"; d.slug = "halden-hustle-street-hustler"; d.year = 1976; d.oneOff = true;
        d.style = BodyStyle::Muscle; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.86f; d.width = 1.84f; d.roofHeight = 1.37f; d.frontOverhang = 0.92f; d.wheelbase = 2.82f;
        d.wheelRadius = 0.325f; d.tyreWidth = 0.17f; d.rimRadius = 0.19f; d.frontTrack = 1.56f; d.rearTrack = 1.44f; d.rearWheelRadius = 0.385f;
        d.clearance = 0.15f; d.bumperFront = 0.3483f; d.bumperRear = 0.3937f; d.beltFront = 0.875f; d.beltRear = 0.9249f;
        d.noseHeight = 0.7782f; d.cowlHeight = 0.9261f; d.deckHeight = 0.9302f; d.tailHeight = 0.8581f;
        d.windshieldBase = 1.66f; d.roofFront = 2.26f; d.roofBack = 3.18f; d.backlightBase = 3.98f; d.tumblehome = 0.7584f;
        d.paints = {glm::vec3(0.949f, 0.6627f, 0.0f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.45f, -0.1f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.4f, 0.22f, -2.41f), glm::vec3(-0.4f, 0.22f, -2.41f)};
        d.hinges = {{"door", {0.9021f, 0.6f, 0.6126f}, {0.1483f, -0.9889f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.941f, 0.72f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9315f, -1.3843f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.37f, 0.86f, 0.16f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1470.0f; d.physics.engineTorque = 690.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6500.0f; d.physics.shiftUpRpm = 6100.0f; d.physics.shiftDownRpm = 3000.0f;
        d.physics.finalDrive = 4.1f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.52f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.35f; d.physics.rearSpringHz = 1.35f; d.physics.brakeTorque = 2300.0f;
        d.physics.dragCoefficient = 0.46f; d.physics.frontalArea = 2.1f; d.physics.frontGrip = 0.88f; d.physics.rearGrip = 1.05f;
        d.physics.suspensionTravel = 0.196f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Linkin' Park Ghost (1966)
        CarDesign d;
        d.make = "Lincolnshire"; d.model = "Linkin' Park Ghost"; d.slug = "lincolnshire-linkin-park-ghost"; d.year = 1966; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.61f; d.width = 2.02f; d.roofHeight = 1.38f; d.frontOverhang = 0.9f; d.wheelbase = 3.2f;
        d.wheelRadius = 0.358f; d.tyreWidth = 0.215f; d.rimRadius = 0.202f; d.frontTrack = 1.577f; d.rearTrack = 1.549f; d.rearWheelRadius = 0.358f;
        d.clearance = 0.14f; d.bumperFront = 0.3575f; d.bumperRear = 0.376f; d.beltFront = 0.875f; d.beltRear = 0.885f;
        d.noseHeight = 0.7978f; d.cowlHeight = 0.885f; d.deckHeight = 0.885f; d.tailHeight = 0.8194f;
        d.windshieldBase = 1.8f; d.roofFront = 2.42f; d.roofBack = 3.92f; d.backlightBase = 4.42f; d.tumblehome = 0.7937f;
        d.paints = {glm::vec3(0.0627f, 0.0941f, 0.1255f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.39f, 0.48f, -0.02f}; d.rearSeatZ = -0.96f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.6f, 0.26f, -2.785f), glm::vec3(-0.6f, 0.26f, -2.785f)};
        d.hinges = {{"door_front", {1.0171f, 0.6f, 0.8267f}, {0.2873f, -0.9578f, -0.0f}, 62.0f}, {"door_rear", {1.0181f, 0.6f, -0.976f}, {-0.1379f, 0.9196f, -0.3678f}, 62.0f}, {"hood", {0.0f, 0.9053f, 0.8142f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8914f, -1.4601f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.865f, 0.32f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2520.0f; d.physics.engineTorque = 626.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 2.8f; d.physics.gearRatios = {2.46f, 1.46f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.55f; d.physics.centerOfMassForward = 0.12f; d.physics.frontSpringHz = 1.1f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.46f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 0.84f; d.physics.rearGrip = 0.84f;
        d.physics.suspensionTravel = 0.265f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Fireball (1970)
        CarDesign d;
        d.make = "Halden Special Vehicles"; d.model = "The Fireball"; d.slug = "halden-special-vehicles-the-fireball"; d.year = 1970; d.oneOff = true;
        d.style = BodyStyle::Muscle; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.6f; d.width = 1.95f; d.roofHeight = 1.37f; d.frontOverhang = 1.18f; d.wheelbase = 2.97f;
        d.wheelRadius = 0.35f; d.tyreWidth = 0.215f; d.rimRadius = 0.19f; d.frontTrack = 1.516f; d.rearTrack = 1.491f; d.rearWheelRadius = 0.35f;
        d.clearance = 0.13f; d.bumperFront = 0.2582f; d.bumperRear = 0.4128f; d.beltFront = 0.8622f; d.beltRear = 0.9053f;
        d.noseHeight = 0.4922f; d.cowlHeight = 0.9159f; d.deckHeight = 0.9053f; d.tailHeight = 0.8414f;
        d.windshieldBase = 2.26f; d.roofFront = 2.86f; d.roofBack = 3.72f; d.backlightBase = 4.72f; d.tumblehome = 0.7616f;
        d.paints = {glm::vec3(0.8784f, 0.3059f, 0.102f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.45f, -0.2f}; d.rearSeatZ = -1.0f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.55f, 0.26f, -2.78f), glm::vec3(-0.55f, 0.26f, -2.78f)};
        d.hinges = {{"door", {0.9417f, 0.6f, 0.4432f}, {0.0105f, -0.9999f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.933f, 0.5491f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.6589f, -1.6575f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.37f, 0.865f, 0.05f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1860.0f; d.physics.engineTorque = 664.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5600.0f; d.physics.shiftDownRpm = 2500.0f;
        d.physics.finalDrive = 3.23f; d.physics.gearRatios = {2.45f, 1.45f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.52f; d.physics.centerOfMassForward = 0.14f; d.physics.frontSpringHz = 1.45f; d.physics.rearSpringHz = 1.45f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.29f; d.physics.frontalArea = 2.1f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.94f;
        d.physics.suspensionTravel = 0.198f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Ironside (1981)
        CarDesign d;
        d.make = "Garland Special Vehicle Ops"; d.model = "Ironside"; d.slug = "garland-special-vehicle-ops-ironside"; d.year = 1981; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.9f; d.width = 1.84f; d.roofHeight = 1.42f; d.frontOverhang = 0.95f; d.wheelbase = 2.745f;
        d.wheelRadius = 0.335f; d.tyreWidth = 0.205f; d.rimRadius = 0.192f; d.frontTrack = 1.49f; d.rearTrack = 1.47f; d.rearWheelRadius = 0.335f;
        d.clearance = 0.16f; d.bumperFront = 0.3675f; d.bumperRear = 0.3853f; d.beltFront = 0.8933f; d.beltRear = 0.899f;
        d.noseHeight = 0.7795f; d.cowlHeight = 0.925f; d.deckHeight = 0.9295f; d.tailHeight = 0.8539f;
        d.windshieldBase = 1.6f; d.roofFront = 2.14f; d.roofBack = 3.56f; d.backlightBase = 3.96f; d.tumblehome = 0.8054f;
        d.paints = {glm::vec3(0.0588f, 0.0588f, 0.0627f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.365f, 0.52f, -0.05f}; d.rearSeatZ = -0.86f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.55f, 0.27f, -2.43f), glm::vec3(-0.55f, 0.27f, -2.43f)};
        d.hinges = {{"door_front", {0.9294f, 0.6f, 0.7117f}, {-0.1455f, -0.9701f, -0.194f}, 62.0f}, {"door_rear", {0.9319f, 0.6f, -0.2483f}, {0.0184f, -0.9998f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.9415f, 0.8391f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9318f, -1.5376f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.37f, 0.905f, 0.24f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1920.0f; d.physics.engineTorque = 470.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 5000.0f; d.physics.shiftUpRpm = 4600.0f; d.physics.shiftDownRpm = 1900.0f;
        d.physics.finalDrive = 3.08f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.55f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.45f; d.physics.rearSpringHz = 1.45f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.44f; d.physics.frontalArea = 2.2f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.92f;
        d.physics.suspensionTravel = 0.188f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Tangle Taxi (1974)
        CarDesign d;
        d.make = "Checkered Motors"; d.model = "Tangle Taxi"; d.slug = "checkered-motors-tangle-taxi"; d.year = 1974; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.2f; d.width = 1.93f; d.roofHeight = 1.6f; d.frontOverhang = 0.92f; d.wheelbase = 3.05f;
        d.wheelRadius = 0.345f; d.tyreWidth = 0.2f; d.rimRadius = 0.192f; d.frontTrack = 1.6f; d.rearTrack = 1.6f; d.rearWheelRadius = 0.345f;
        d.clearance = 0.19f; d.bumperFront = 0.38f; d.bumperRear = 0.42f; d.beltFront = 0.9493f; d.beltRear = 0.9659f;
        d.noseHeight = 0.8477f; d.cowlHeight = 1.04f; d.deckHeight = 1.0274f; d.tailHeight = 0.8276f;
        d.windshieldBase = 1.72f; d.roofFront = 2.1f; d.roofBack = 3.82f; d.backlightBase = 4.22f; d.tumblehome = 0.8153f;
        d.paints = {glm::vec3(0.9569f, 0.7686f, 0.1882f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.6f, 0.1f}; d.rearSeatZ = -1.02f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.3f, -2.58f), glm::vec3(-0.5f, 0.3f, -2.58f)};
        d.hinges = {{"door_front", {0.9543f, 0.6f, 0.7517f}, {0.0561f, -0.9984f, -0.0f}, 62.0f}, {"door_rear", {0.9565f, 0.6f, -0.3283f}, {-0.0741f, -0.9259f, -0.3704f}, 62.0f}, {"hood", {0.0f, 1.044f, 0.8383f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 1.0179f, -1.7003f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.38f, 0.985f, 0.38f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1780.0f; d.physics.engineTorque = 339.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4600.0f; d.physics.shiftUpRpm = 4200.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 3.31f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.62f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.2f; d.physics.rearSpringHz = 1.25f; d.physics.brakeTorque = 2300.0f;
        d.physics.dragCoefficient = 0.48f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.223f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Marcade Flyer (1964)
        CarDesign d;
        d.make = "Holloway Coachworks"; d.model = "Marcade Flyer"; d.slug = "holloway-coachworks-marcade-flyer"; d.year = 1964; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.12f; d.width = 1.62f; d.roofHeight = 1.16f; d.frontOverhang = 0.86f; d.wheelbase = 2.3f;
        d.wheelRadius = 0.318f; d.tyreWidth = 0.185f; d.rimRadius = 0.198f; d.frontTrack = 1.33f; d.rearTrack = 1.32f; d.rearWheelRadius = 0.318f;
        d.clearance = 0.12f; d.bumperFront = 0.2471f; d.bumperRear = 0.2708f; d.beltFront = 0.7305f; d.beltRear = 0.7703f;
        d.noseHeight = 0.5308f; d.cowlHeight = 0.7972f; d.deckHeight = 0.7765f; d.tailHeight = 0.7623f;
        d.windshieldBase = 1.62f; d.roofFront = 2.12f; d.roofBack = 2.62f; d.backlightBase = 3.76f; d.tumblehome = 0.728f;
        d.paints = {glm::vec3(0.6902f, 0.149f, 0.1765f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.3f, 0.29f, -0.29f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.4f, 0.19f, -2.04f), glm::vec3(-0.4f, 0.19f, -2.04f)};
        d.hinges = {{"door", {0.7338f, 0.6f, 0.3826f}, {0.4037f, -0.8971f, -0.1794f}, 62.0f}, {"hood", {0.0f, 0.6453f, 1.9503f}, {1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.7769f, -1.4618f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.3f, 0.715f, -0.04f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1010.0f; d.physics.engineTorque = 294.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 7800.0f; d.physics.shiftUpRpm = 7300.0f; d.physics.shiftDownRpm = 4000.0f;
        d.physics.finalDrive = 4.0f; d.physics.gearRatios = {3.0f, 2.02f, 1.52f, 1.23f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.4f; d.physics.centerOfMassForward = -0.04f; d.physics.frontSpringHz = 1.75f; d.physics.rearSpringHz = 1.85f; d.physics.brakeTorque = 1900.0f;
        d.physics.dragCoefficient = 0.37f; d.physics.frontalArea = 1.55f; d.physics.frontGrip = 0.98f; d.physics.rearGrip = 0.97f;
        d.physics.suspensionTravel = 0.121f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // South Shoar Sleeper (1984)
        CarDesign d;
        d.make = "Hoshida"; d.model = "South Shoar Sleeper"; d.slug = "hoshida-south-shoar-sleeper"; d.year = 1984; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.66f; d.width = 1.69f; d.roofHeight = 1.395f; d.frontOverhang = 0.86f; d.wheelbase = 2.645f;
        d.wheelRadius = 0.318f; d.tyreWidth = 0.205f; d.rimRadius = 0.19f; d.frontTrack = 1.43f; d.rearTrack = 1.43f; d.rearWheelRadius = 0.318f;
        d.clearance = 0.125f; d.bumperFront = 0.2682f; d.bumperRear = 0.3231f; d.beltFront = 0.8449f; d.beltRear = 0.8606f;
        d.noseHeight = 0.7394f; d.cowlHeight = 0.883f; d.deckHeight = 0.8939f; d.tailHeight = 0.8385f;
        d.windshieldBase = 1.42f; d.roofFront = 1.98f; d.roofBack = 3.34f; d.backlightBase = 3.8f; d.tumblehome = 0.7899f;
        d.paints = {glm::vec3(0.4314f, 0.4314f, 0.4078f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.345f, 0.47f, -0.06f}; d.rearSeatZ = -0.84f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.22f, -2.31f), glm::vec3(-0.5f, 0.22f, -2.31f)};
        d.hinges = {{"door_front", {0.8543f, 0.6f, 0.7717f}, {0.1379f, -0.9196f, 0.3678f}, 62.0f}, {"door_rear", {0.8574f, 0.6f, -0.2083f}, {0.1379f, -0.9196f, -0.3678f}, 62.0f}, {"hood", {0.0f, 1.4143f, 0.899f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8953f, -1.5218f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.345f, 0.855f, 0.16f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1430.0f; d.physics.engineTorque = 640.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 7500.0f; d.physics.shiftUpRpm = 7000.0f; d.physics.shiftDownRpm = 3500.0f;
        d.physics.finalDrive = 3.7f; d.physics.gearRatios = {3.29f, 1.98f, 1.38f, 1.0f, 0.78f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.49f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.7f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.39f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.02f;
        d.physics.suspensionTravel = 0.136f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Corner Kid (1993)
        CarDesign d;
        d.make = "Sorano"; d.model = "Corner Kid"; d.slug = "sorano-corner-kid"; d.year = 1993; d.oneOff = true;
        d.style = BodyStyle::Hatchback; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.09f; d.width = 1.71f; d.roofHeight = 1.305f; d.frontOverhang = 0.8f; d.wheelbase = 2.57f;
        d.wheelRadius = 0.302f; d.tyreWidth = 0.205f; d.rimRadius = 0.205f; d.frontTrack = 1.475f; d.rearTrack = 1.47f; d.rearWheelRadius = 0.302f;
        d.clearance = 0.11f; d.bumperFront = 0.1915f; d.bumperRear = 0.2455f; d.beltFront = 0.8198f; d.beltRear = 0.8526f;
        d.noseHeight = 0.652f; d.cowlHeight = 0.8669f; d.deckHeight = 0.8628f; d.tailHeight = 0.8427f;
        d.windshieldBase = 1.22f; d.roofFront = 2.02f; d.roofBack = 3.36f; d.backlightBase = 3.86f; d.tumblehome = 0.7517f;
        d.paints = {glm::vec3(0.3569f, 0.1647f, 0.5255f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.35f, 0.44f, -0.13f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.48f, 0.21f, -2.025f), glm::vec3(-0.48f, 0.21f, -2.025f)};
        d.hinges = {{"door", {0.8661f, 0.6f, 0.6467f}, {-0.0782f, -0.9776f, 0.1955f}, 62.0f}, {"hood", {0.0f, 0.8841f, 0.765f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8626f, -1.5343f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.35f, 0.845f, 0.14f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1090.0f; d.physics.engineTorque = 210.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 8200.0f; d.physics.shiftUpRpm = 7700.0f; d.physics.shiftDownRpm = 4500.0f;
        d.physics.finalDrive = 4.4f; d.physics.gearRatios = {3.23f, 2.11f, 1.46f, 1.11f, 0.85f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.46f; d.physics.centerOfMassForward = 0.26f; d.physics.frontSpringHz = 1.9f; d.physics.rearSpringHz = 2.0f; d.physics.brakeTorque = 2100.0f;
        d.physics.dragCoefficient = 0.34f; d.physics.frontalArea = 1.85f; d.physics.frontGrip = 1.02f; d.physics.rearGrip = 1.0f;
        d.physics.suspensionTravel = 0.119f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Last Run (1999)
        CarDesign d;
        d.make = "Sorano"; d.model = "Last Run"; d.slug = "sorano-last-run"; d.year = 1999; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.36f; d.width = 1.7f; d.roofHeight = 1.42f; d.frontOverhang = 0.85f; d.wheelbase = 2.615f;
        d.wheelRadius = 0.305f; d.tyreWidth = 0.185f; d.rimRadius = 0.185f; d.frontTrack = 1.48f; d.rearTrack = 1.48f; d.rearWheelRadius = 0.305f;
        d.clearance = 0.155f; d.bumperFront = 0.233f; d.bumperRear = 0.2954f; d.beltFront = 0.8766f; d.beltRear = 0.92f;
        d.noseHeight = 0.6858f; d.cowlHeight = 0.9387f; d.deckHeight = 0.9505f; d.tailHeight = 0.9066f;
        d.windshieldBase = 1.24f; d.roofFront = 2.04f; d.roofBack = 3.22f; d.backlightBase = 3.86f; d.tumblehome = 0.7569f;
        d.paints = {glm::vec3(0.7176f, 0.7255f, 0.7412f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.35f, 0.52f, -0.08f}; d.rearSeatZ = -0.86f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.46f, 0.24f, -2.16f), glm::vec3(-0.46f, 0.24f, -2.16f)};
        d.hinges = {{"door_front", {0.8583f, 0.6f, 0.7417f}, {0.1379f, -0.9196f, -0.3678f}, 62.0f}, {"door_rear", {0.8597f, 0.6f, -0.3333f}, {0.1379f, -0.9196f, -0.3678f}, 62.0f}, {"hood", {0.0f, 0.9563f, 0.8802f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9519f, -1.72f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.35f, 0.91f, 0.2f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1180.0f; d.physics.engineTorque = 175.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6500.0f; d.physics.shiftUpRpm = 6000.0f; d.physics.shiftDownRpm = 2700.0f;
        d.physics.finalDrive = 3.82f; d.physics.gearRatios = {3.58f, 2.02f, 1.35f, 0.98f, 0.69f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.51f; d.physics.centerOfMassForward = 0.24f; d.physics.frontSpringHz = 1.45f; d.physics.rearSpringHz = 1.5f; d.physics.brakeTorque = 2000.0f;
        d.physics.dragCoefficient = 0.33f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 0.94f; d.physics.rearGrip = 0.94f;
        d.physics.suspensionTravel = 0.158f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Northern Ghost (1988)
        CarDesign d;
        d.make = "Voltaic Prototype Shop"; d.model = "Northern Ghost"; d.slug = "voltaic-prototype-shop-northern-ghost"; d.year = 1988; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.31f; d.width = 1.76f; d.roofHeight = 1.28f; d.frontOverhang = 0.84f; d.wheelbase = 2.51f;
        d.wheelRadius = 0.3f; d.tyreWidth = 0.17f; d.rimRadius = 0.19f; d.frontTrack = 1.47f; d.rearTrack = 1.17f; d.rearWheelRadius = 0.3f;
        d.clearance = 0.13f; d.bumperFront = 0.1915f; d.bumperRear = 0.3143f; d.beltFront = 0.7833f; d.beltRear = 0.8211f;
        d.noseHeight = 0.5889f; d.cowlHeight = 0.8283f; d.deckHeight = 0.8377f; d.tailHeight = 0.8177f;
        d.windshieldBase = 1.06f; d.roofFront = 1.94f; d.roofBack = 2.96f; d.backlightBase = 4.0f; d.tumblehome = 0.7143f;
        d.paints = {glm::vec3(0.9098f, 0.9255f, 0.9373f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.35f, 0.41f, -0.17f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {};
        d.hinges = {{"door", {0.8666f, 0.6f, 0.7171f}, {0.1455f, -0.9701f, -0.194f}, 62.0f}, {"hood", {0.0f, 0.8385f, 0.8597f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8363f, -1.8716f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.35f, 0.825f, 0.1f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1400.0f; d.physics.engineTorque = 149.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 13000.0f; d.physics.shiftUpRpm = 12600.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 10.95f; d.physics.gearRatios = {1.0f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.42f; d.physics.centerOfMassForward = 0.12f; d.physics.frontSpringHz = 1.45f; d.physics.rearSpringHz = 1.45f; d.physics.brakeTorque = 2000.0f;
        d.physics.dragCoefficient = 0.19f; d.physics.frontalArea = 1.8f; d.physics.frontGrip = 0.9f; d.physics.rearGrip = 0.9f;
        d.physics.suspensionTravel = 0.158f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Millennial (2000)
        CarDesign d;
        d.make = "Voltaic"; d.model = "The Millennial"; d.slug = "voltaic-the-millennial"; d.year = 2000; d.oneOff = true;
        d.style = BodyStyle::Hatchback; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.24f; d.width = 1.78f; d.roofHeight = 1.43f; d.frontOverhang = 0.66f; d.wheelbase = 2.86f;
        d.wheelRadius = 0.345f; d.tyreWidth = 0.205f; d.rimRadius = 0.252f; d.frontTrack = 1.5f; d.rearTrack = 1.5f; d.rearWheelRadius = 0.345f;
        d.clearance = 0.14f; d.bumperFront = 0.2092f; d.bumperRear = 0.2817f; d.beltFront = 0.8322f; d.beltRear = 0.952f;
        d.noseHeight = 0.7625f; d.cowlHeight = 0.8825f; d.deckHeight = 0.9693f; d.tailHeight = 0.9695f;
        d.windshieldBase = 0.86f; d.roofFront = 1.76f; d.roofBack = 3.62f; d.backlightBase = 4.08f; d.tumblehome = 0.7516f;
        d.paints = {glm::vec3(0.6588f, 0.7059f, 0.7529f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.36f, 0.54f, -0.02f}; d.rearSeatZ = -0.9f; d.hasRearSeat = true;
        d.tailpipes = {};
        d.hinges = {{"door_front", {0.9058f, 0.6f, 1.0276f}, {0.1455f, -0.9701f, -0.194f}, 62.0f}, {"door_rear", {0.9073f, 0.6f, -1.04f}, {0.0782f, 0.9776f, -0.1955f}, 62.0f}, {"hood", {0.0f, 0.8582f, 1.2489f}, {-1.0f, 0.0f, 0.0f}, 48.0f}, {"trunk", {0.0f, 0.9748f, -1.728f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.36f, 0.915f, 0.3f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1620.0f; d.physics.engineTorque = 290.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 12000.0f; d.physics.shiftUpRpm = 11600.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 9.2f; d.physics.gearRatios = {1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.45f; d.physics.centerOfMassForward = 0.04f; d.physics.frontSpringHz = 1.6f; d.physics.rearSpringHz = 1.65f; d.physics.brakeTorque = 2500.0f;
        d.physics.dragCoefficient = 0.26f; d.physics.frontalArea = 2.15f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.0f;
        d.physics.suspensionTravel = 0.157f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Pemberton Bespoke (2019)
        CarDesign d;
        d.make = "Pemberton Motor Company"; d.model = "Pemberton Bespoke"; d.slug = "pemberton-motor-company-pemberton-bespoke"; d.year = 2019; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.86f; d.width = 2.03f; d.roofHeight = 1.2f; d.frontOverhang = 1.02f; d.wheelbase = 2.78f;
        d.wheelRadius = 0.348f; d.tyreWidth = 0.275f; d.rimRadius = 0.262f; d.frontTrack = 1.7f; d.rearTrack = 1.65f; d.rearWheelRadius = 0.362f;
        d.clearance = 0.11f; d.bumperFront = 0.1627f; d.bumperRear = 0.2555f; d.beltFront = 0.7759f; d.beltRear = 0.842f;
        d.noseHeight = 0.5512f; d.cowlHeight = 0.7841f; d.deckHeight = 0.842f; d.tailHeight = 0.8116f;
        d.windshieldBase = 1.42f; d.roofFront = 2.28f; d.roofBack = 2.92f; d.backlightBase = 4.36f; d.tumblehome = 0.6897f;
        d.paints = {glm::vec3(0.8314f, 0.6863f, 0.2157f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.36f, 0.32f, -0.26f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.2f, 0.4f, -2.41f), glm::vec3(-0.2f, 0.4f, -2.41f)};
        d.hinges = {{"door", {0.9618f, 0.6f, 0.6464f}, {0.2425f, -0.9702f, -0.0f}, 60.0f}, {"hood", {0.0f, 0.8062f, 0.7982f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.7934f, -1.5869f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.36f, 0.7f, -0.04f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1780.0f; d.physics.engineTorque = 1000.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 8200.0f; d.physics.shiftUpRpm = 7800.0f; d.physics.shiftDownRpm = 4300.0f;
        d.physics.finalDrive = 3.1f; d.physics.gearRatios = {3.42f, 2.35f, 1.77f, 1.4f, 1.12f, 0.88f, 0.69f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.4f; d.physics.centerOfMassForward = -0.12f; d.physics.frontSpringHz = 2.1f; d.physics.rearSpringHz = 2.2f; d.physics.brakeTorque = 3900.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 1.1f; d.physics.rearGrip = 1.14f;
        d.physics.suspensionTravel = 0.086f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Stockyard Bull (1972)
        CarDesign d;
        d.make = "Garland Truck Division"; d.model = "Stockyard Bull"; d.slug = "garland-truck-division-stockyard-bull"; d.year = 1972; d.oneOff = true;
        d.style = BodyStyle::Pickup; d.twoDoors = true; d.convertible = false; d.bed = true;
        d.length = 5.24f; d.width = 2.0f; d.roofHeight = 1.79f; d.frontOverhang = 0.88f; d.wheelbase = 3.03f;
        d.wheelRadius = 0.375f; d.tyreWidth = 0.215f; d.rimRadius = 0.2f; d.frontTrack = 1.62f; d.rearTrack = 1.58f; d.rearWheelRadius = 0.375f;
        d.clearance = 0.22f; d.bumperFront = 0.4581f; d.bumperRear = 0.4784f; d.beltFront = 1.0737f; d.beltRear = 1.0832f;
        d.noseHeight = 0.9765f; d.cowlHeight = 1.115f; d.deckHeight = 1.1065f; d.tailHeight = 1.075f;
        d.windshieldBase = 1.52f; d.roofFront = 1.9f; d.roofBack = 2.74f; d.backlightBase = 2.94f; d.tumblehome = 0.8466f;
        d.paints = {glm::vec3(0.4784f, 0.1216f, 0.0784f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.8f, 0.12f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.55f, 0.36f, -2.6f), glm::vec3(-0.55f, 0.36f, -2.6f)};
        d.hinges = {{"door", {1.0081f, 0.6f, 1.0217f}, {0.0194f, -0.9998f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.134f, 1.1091f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.38f, 1.12f, 0.46f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1990.0f; d.physics.engineTorque = 515.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 3.73f; d.physics.gearRatios = {3.06f, 1.63f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.68f; d.physics.centerOfMassForward = 0.16f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.55f; d.physics.brakeTorque = 2600.0f;
        d.physics.dragCoefficient = 0.52f; d.physics.frontalArea = 2.85f; d.physics.frontGrip = 0.84f; d.physics.rearGrip = 0.84f;
        d.physics.suspensionTravel = 0.207f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // The Snowbird (1979)
        CarDesign d;
        d.make = "Garland"; d.model = "The Snowbird"; d.slug = "garland-the-snowbird"; d.year = 1979; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.69f; d.width = 2.02f; d.roofHeight = 1.9f; d.frontOverhang = 0.87f; d.wheelbase = 2.705f;
        d.wheelRadius = 0.4f; d.tyreWidth = 0.25f; d.rimRadius = 0.2f; d.frontTrack = 1.67f; d.rearTrack = 1.6f; d.rearWheelRadius = 0.4f;
        d.clearance = 0.27f; d.bumperFront = 0.538f; d.bumperRear = 0.5579f; d.beltFront = 1.1438f; d.beltRear = 1.16f;
        d.noseHeight = 1.0557f; d.cowlHeight = 1.185f; d.deckHeight = 1.1755f; d.tailHeight = 1.1755f;
        d.windshieldBase = 1.42f; d.roofFront = 1.84f; d.roofBack = 4.4f; d.backlightBase = 4.56f; d.tumblehome = 0.8443f;
        d.paints = {glm::vec3(0.8471f, 0.8275f, 0.7686f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.88f, 0.06f}; d.rearSeatZ = -0.8f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.58f, 0.42f, -2.325f), glm::vec3(-0.58f, 0.42f, -2.325f)};
        d.hinges = {{"door", {0.9998f, 0.6f, 0.8587f}, {-0.0029f, -1.0f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.2037f, 0.9341f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.38f, 1.17f, 0.36f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2480.0f; d.physics.engineTorque = 460.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4600.0f; d.physics.shiftUpRpm = 4200.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 4.1f; d.physics.gearRatios = {3.52f, 2.27f, 1.46f, 1.0f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.74f; d.physics.centerOfMassForward = 0.2f; d.physics.frontSpringHz = 1.55f; d.physics.rearSpringHz = 1.6f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.56f; d.physics.frontalArea = 3.1f; d.physics.frontGrip = 0.86f; d.physics.rearGrip = 0.86f;
        d.physics.suspensionTravel = 0.163f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Riverboat (1962)
        CarDesign d;
        d.make = "Kessick Motor Works"; d.model = "Riverboat"; d.slug = "kessick-motor-works-riverboat"; d.year = 1962; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.36f; d.width = 1.57f; d.roofHeight = 1.5f; d.frontOverhang = 1.06f; d.wheelbase = 2.13f;
        d.wheelRadius = 0.318f; d.tyreWidth = 0.165f; d.rimRadius = 0.17f; d.frontTrack = 1.24f; d.rearTrack = 1.26f; d.rearWheelRadius = 0.318f;
        d.clearance = 0.25f; d.bumperFront = 0.4262f; d.bumperRear = 0.4071f; d.beltFront = 0.8559f; d.beltRear = 0.878f;
        d.noseHeight = 0.9031f; d.cowlHeight = 0.905f; d.deckHeight = 0.8992f; d.tailHeight = 0.877f;
        d.windshieldBase = 1.4f; d.roofFront = 1.72f; d.roofBack = 2.57f; d.backlightBase = 3.02f; d.tumblehome = 0.888f;
        d.paints = {glm::vec3(0.1725f, 0.4314f, 0.5608f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.31f, 0.58f, -0.05f}; d.rearSeatZ = -0.62f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.62f, -2.16f), glm::vec3(-0.5f, 0.62f, -2.16f)};
        d.hinges = {{"door", {0.7974f, 0.6f, 0.6217f}, {0.2822f, -0.9407f, -0.1881f}, 62.0f}, {"hood", {0.0f, 0.9228f, 0.8691f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9014f, -1.0869f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.31f, 0.885f, 0.2f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1130.0f; d.physics.engineTorque = 88.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 5600.0f; d.physics.shiftUpRpm = 5200.0f; d.physics.shiftDownRpm = 2300.0f;
        d.physics.finalDrive = 4.55f; d.physics.gearRatios = {4.1f, 2.33f, 1.5f, 1.05f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.56f; d.physics.centerOfMassForward = -0.14f; d.physics.frontSpringHz = 1.35f; d.physics.rearSpringHz = 1.4f; d.physics.brakeTorque = 1700.0f;
        d.physics.dragCoefficient = 0.44f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.186f; d.physics.maxSteerDegrees = 26.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Pullmine Parlor (1926)
        CarDesign d;
        d.make = "Pullmine Car Co."; d.model = "Pullmine Parlor"; d.slug = "pullmine-car-co-pullmine-parlor"; d.year = 1926; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.1f; d.width = 1.78f; d.roofHeight = 1.7f; d.frontOverhang = 0.82f; d.wheelbase = 3.43f;
        d.wheelRadius = 0.415f; d.tyreWidth = 0.135f; d.rimRadius = 0.285f; d.frontTrack = 1.43f; d.rearTrack = 1.45f; d.rearWheelRadius = 0.415f;
        d.clearance = 0.24f; d.bumperFront = 0.52f; d.bumperRear = 0.55f; d.beltFront = 1.0959f; d.beltRear = 1.1319f;
        d.noseHeight = 1.165f; d.cowlHeight = 1.165f; d.deckHeight = 1.1526f; d.tailHeight = 1.15f;
        d.windshieldBase = 2.12f; d.roofFront = 2.13f; d.roofBack = 4.07f; d.backlightBase = 4.52f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.2314f, 0.1176f, 0.102f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.35f, 0.84f, -0.17f}; d.rearSeatZ = -1.72f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.4f, 0.4f, -2.53f), glm::vec3(-0.4f, 0.4f, -2.53f)};
        d.hinges = {{"hood", {0.0f, 1.165f, 0.0f}, {0.0f, 0.0f, 1.0f}, 60.0f}, {"door_front", {0.6887f, 0.6f, 0.3515f}, {-0.0305f, -0.9995f, -0.0f}, 62.0f}, {"door_rear", {0.7232f, 0.6f, -1.2318f}, {0.0337f, 0.9994f, 0.0f}, 62.0f}, {"steering", {0.35f, 1.09f, 0.1f}, {0.0f, 0.6157f, -0.788f}, 170.0f}};
        d.physics.mass = 1870.0f; d.physics.engineTorque = 265.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3400.0f; d.physics.shiftUpRpm = 3100.0f; d.physics.shiftDownRpm = 1300.0f;
        d.physics.finalDrive = 4.45f; d.physics.gearRatios = {3.2f, 1.85f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.68f; d.physics.centerOfMassForward = -0.02f; d.physics.frontSpringHz = 1.3f; d.physics.rearSpringHz = 1.3f; d.physics.brakeTorque = 1900.0f;
        d.physics.dragCoefficient = 0.72f; d.physics.frontalArea = 2.55f; d.physics.frontGrip = 0.72f; d.physics.rearGrip = 0.72f;
        d.physics.suspensionTravel = 0.177f; d.physics.maxSteerDegrees = 26.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Blew Island Runner (1931)
        CarDesign d;
        d.make = "Packwood"; d.model = "Blew Island Runner"; d.slug = "packwood-blew-island-runner"; d.year = 1931; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.05f; d.width = 1.86f; d.roofHeight = 1.8f; d.frontOverhang = 0.78f; d.wheelbase = 3.41f;
        d.wheelRadius = 0.385f; d.tyreWidth = 0.16f; d.rimRadius = 0.245f; d.frontTrack = 1.47f; d.rearTrack = 1.5f; d.rearWheelRadius = 0.385f;
        d.clearance = 0.23f; d.bumperFront = 0.5f; d.bumperRear = 0.53f; d.beltFront = 1.13f; d.beltRear = 1.13f;
        d.noseHeight = 1.175f; d.cowlHeight = 1.18f; d.deckHeight = 1.1507f; d.tailHeight = 1.15f;
        d.windshieldBase = 2.08f; d.roofFront = 2.2f; d.roofBack = 4.48f; d.backlightBase = 4.6f; d.tumblehome = 0.9048f;
        d.paints = {glm::vec3(0.1216f, 0.1647f, 0.2667f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.35f, 0.86f, -0.1f}; d.rearSeatZ = -1.2f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.42f, 0.38f, -2.505f), glm::vec3(-0.42f, 0.38f, -2.505f)};
        d.hinges = {{"hood", {0.0f, 1.175f, 0.0f}, {0.0f, 0.0f, 1.0f}, 25.0f}, {"door_front", {0.7514f, 0.6f, -0.3573f}, {0.0782f, 0.9776f, -0.1955f}, 56.0f}, {"door_rear", {0.7528f, 0.6f, -0.3533f}, {-0.0282f, -0.9996f, -0.0f}, 62.0f}, {"steering", {0.35f, 1.12f, 0.1f}, {0.0f, 0.5878f, -0.809f}, 170.0f}};
        d.physics.mass = 2160.0f; d.physics.engineTorque = 390.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3700.0f; d.physics.shiftUpRpm = 3400.0f; d.physics.shiftDownRpm = 1300.0f;
        d.physics.finalDrive = 4.07f; d.physics.gearRatios = {2.95f, 1.66f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.7f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 1.25f; d.physics.rearSpringHz = 1.25f; d.physics.brakeTorque = 2100.0f;
        d.physics.dragCoefficient = 0.66f; d.physics.frontalArea = 2.75f; d.physics.frontGrip = 0.74f; d.physics.rearGrip = 0.74f;
        d.physics.suspensionTravel = 0.189f; d.physics.maxSteerDegrees = 22.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Old Post Courier (1948)
        CarDesign d;
        d.make = "Garland"; d.model = "Old Post Courier"; d.slug = "garland-old-post-courier"; d.year = 1948; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.1f; d.width = 1.92f; d.roofHeight = 1.92f; d.frontOverhang = 0.86f; d.wheelbase = 2.95f;
        d.wheelRadius = 0.37f; d.tyreWidth = 0.17f; d.rimRadius = 0.205f; d.frontTrack = 1.5f; d.rearTrack = 1.56f; d.rearWheelRadius = 0.37f;
        d.clearance = 0.23f; d.bumperFront = 0.48f; d.bumperRear = 0.4994f; d.beltFront = 1.1306f; d.beltRear = 1.14f;
        d.noseHeight = 1.03f; d.cowlHeight = 1.2597f; d.deckHeight = 1.15f; d.tailHeight = 1.15f;
        d.windshieldBase = 1.42f; d.roofFront = 1.72f; d.roofBack = 4.96f; d.backlightBase = 5.01f; d.tumblehome = 0.9437f;
        d.paints = {glm::vec3(0.1412f, 0.2706f, 0.1843f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.37f, 0.86f, 0.14f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.52f, 0.38f, -2.53f), glm::vec3(-0.52f, 0.38f, -2.53f)};
        d.hinges = {{"door", {0.9151f, 0.6f, 0.8912f}, {-0.0322f, -0.9995f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.2714f, 1.0904f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.37f, 1.15f, 0.42f}, {0.0f, 0.6428f, -0.766f}, 170.0f}};
        d.physics.mass = 2250.0f; d.physics.engineTorque = 275.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3700.0f; d.physics.shiftUpRpm = 3400.0f; d.physics.shiftDownRpm = 1400.0f;
        d.physics.finalDrive = 4.11f; d.physics.gearRatios = {6.4f, 3.1f, 1.69f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.82f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.55f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.58f; d.physics.frontalArea = 3.1f; d.physics.frontGrip = 0.78f; d.physics.rearGrip = 0.78f;
        d.physics.suspensionTravel = 0.147f; d.physics.maxSteerDegrees = 30.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Carlisle (1940)
        CarDesign d;
        d.make = "Packwood"; d.model = "Carlisle"; d.slug = "packwood-carlisle"; d.year = 1940; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.3f; d.width = 1.96f; d.roofHeight = 1.66f; d.frontOverhang = 0.8f; d.wheelbase = 3.4f;
        d.wheelRadius = 0.38f; d.tyreWidth = 0.18f; d.rimRadius = 0.205f; d.frontTrack = 1.5f; d.rearTrack = 1.54f; d.rearWheelRadius = 0.38f;
        d.clearance = 0.21f; d.bumperFront = 0.5f; d.bumperRear = 0.54f; d.beltFront = 1.12f; d.beltRear = 1.1003f;
        d.noseHeight = 1.16f; d.cowlHeight = 1.17f; d.deckHeight = 1.1365f; d.tailHeight = 1.04f;
        d.windshieldBase = 2.16f; d.roofFront = 2.34f; d.roofBack = 4.34f; d.backlightBase = 4.62f; d.tumblehome = 0.8684f;
        d.paints = {glm::vec3(0.6196f, 0.5804f, 0.4784f), glm::vec3(0.051f, 0.051f, 0.0549f), glm::vec3(0.1137f, 0.1647f, 0.2275f), glm::vec3(0.2314f, 0.1647f, 0.1333f), glm::vec3(0.1843f, 0.2275f, 0.1725f), glm::vec3(0.3529f, 0.1176f, 0.1176f), glm::vec3(0.4314f, 0.4157f, 0.3686f), glm::vec3(0.1373f, 0.149f, 0.1686f), glm::vec3(0.2902f, 0.2549f, 0.2118f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.8f, -0.3f}; d.rearSeatZ = -1.36f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.42f, 0.38f, -2.63f), glm::vec3(-0.42f, 0.38f, -2.63f)};
        d.hinges = {{"hood", {0.0f, 1.16f, 0.0f}, {0.0f, 0.0f, 1.0f}, 60.0f}, {"door_front", {0.7799f, 0.6f, 0.3515f}, {-0.0741f, -0.9259f, -0.3704f}, 62.0f}, {"door_rear", {0.855f, 0.6f, -1.0918f}, {0.1379f, 0.9196f, -0.3678f}, 62.0f}, {"steering", {0.36f, 1.1f, -0.06f}, {0.0f, 0.5878f, -0.809f}, 170.0f}};
        d.physics.mass = 2050.0f; d.physics.engineTorque = 340.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3600.0f; d.physics.shiftUpRpm = 3300.0f; d.physics.shiftDownRpm = 1300.0f;
        d.physics.finalDrive = 4.09f; d.physics.gearRatios = {2.43f, 1.53f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.68f; d.physics.centerOfMassForward = 0.04f; d.physics.frontSpringHz = 1.15f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 2200.0f;
        d.physics.dragCoefficient = 0.58f; d.physics.frontalArea = 2.7f; d.physics.frontGrip = 0.76f; d.physics.rearGrip = 0.76f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 24.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Clermont (1962)
        CarDesign d;
        d.make = "Packwood"; d.model = "Clermont"; d.slug = "packwood-clermont"; d.year = 1962; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.74f; d.width = 2.02f; d.roofHeight = 1.44f; d.frontOverhang = 1.02f; d.wheelbase = 3.38f;
        d.wheelRadius = 0.37f; d.tyreWidth = 0.215f; d.rimRadius = 0.19f; d.frontTrack = 1.62f; d.rearTrack = 1.6f; d.rearWheelRadius = 0.37f;
        d.clearance = 0.16f; d.bumperFront = 0.3508f; d.bumperRear = 0.3685f; d.beltFront = 0.8919f; d.beltRear = 0.8889f;
        d.noseHeight = 0.8067f; d.cowlHeight = 0.8919f; d.deckHeight = 0.8889f; d.tailHeight = 0.8628f;
        d.windshieldBase = 2.2f; d.roofFront = 2.76f; d.roofBack = 4.24f; d.backlightBase = 4.7f; d.tumblehome = 0.875f;
        d.paints = {glm::vec3(0.698f, 0.7216f, 0.7412f), glm::vec3(0.0627f, 0.0627f, 0.0706f), glm::vec3(0.9176f, 0.902f, 0.8549f), glm::vec3(0.1216f, 0.3059f, 0.4745f), glm::vec3(0.549f, 0.1098f, 0.1098f), glm::vec3(0.8471f, 0.698f, 0.3529f), glm::vec3(0.3098f, 0.4353f, 0.3216f), glm::vec3(0.6627f, 0.7059f, 0.7216f), glm::vec3(0.4353f, 0.1765f, 0.2392f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.4f, 0.54f, -0.4f}; d.rearSeatZ = -1.4f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.52f, 0.28f, -2.85f), glm::vec3(-0.52f, 0.28f, -2.85f)};
        d.hinges = {{"door_front", {1.0135f, 0.6f, 0.5717f}, {-0.0741f, -0.9259f, 0.3704f}, 62.0f}, {"door_rear", {1.0131f, 0.6f, -1.1517f}, {-0.1455f, 0.9701f, 0.194f}, 62.0f}, {"hood", {0.0f, 0.8976f, 0.5371f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8549f, -1.5831f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.94f, 0.02f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2400.0f; d.physics.engineTorque = 630.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4400.0f; d.physics.shiftUpRpm = 4000.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 2.89f; d.physics.gearRatios = {2.4f, 1.47f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.56f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.1f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.47f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Ashgrove (1972)
        CarDesign d;
        d.make = "Packwood"; d.model = "Ashgrove"; d.slug = "packwood-ashgrove"; d.year = 1972; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 6.3f; d.width = 2.04f; d.roofHeight = 1.78f; d.frontOverhang = 1.04f; d.wheelbase = 3.9f;
        d.wheelRadius = 0.38f; d.tyreWidth = 0.225f; d.rimRadius = 0.19f; d.frontTrack = 1.64f; d.rearTrack = 1.62f; d.rearWheelRadius = 0.38f;
        d.clearance = 0.17f; d.bumperFront = 0.3508f; d.bumperRear = 0.3674f; d.beltFront = 0.8937f; d.beltRear = 0.92f;
        d.noseHeight = 0.8067f; d.cowlHeight = 0.8937f; d.deckHeight = 0.92f; d.tailHeight = 0.92f;
        d.windshieldBase = 2.24f; d.roofFront = 2.8f; d.roofBack = 6.1f; d.backlightBase = 6.24f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.6f, 0.6196f, 0.6392f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.4f, 0.54f, -0.42f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.52f, 0.28f, -3.13f), glm::vec3(-0.52f, 0.28f, -3.13f)};
        d.hinges = {{"door_front", {1.0152f, 0.6f, 0.8317f}, {-0.0248f, -0.9997f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.8981f, 0.8572f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.574f, -2.8523f}, {1.0f, 0.0f, 0.0f}, 88.0f}, {"steering", {0.4f, 0.94f, 0.0f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2950.0f; d.physics.engineTorque = 610.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4400.0f; d.physics.shiftUpRpm = 4000.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 3.15f; d.physics.gearRatios = {2.48f, 1.48f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.66f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 1.15f; d.physics.rearSpringHz = 1.3f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.55f; d.physics.frontalArea = 3.1f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Spark (1957)
        CarDesign d;
        d.make = "Voltaic"; d.model = "Spark"; d.slug = "voltaic-spark"; d.year = 1957; d.oneOff = true;
        d.style = BodyStyle::Hatchback; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 2.92f; d.width = 1.4f; d.roofHeight = 1.34f; d.frontOverhang = 0.52f; d.wheelbase = 1.92f;
        d.wheelRadius = 0.255f; d.tyreWidth = 0.125f; d.rimRadius = 0.127f; d.frontTrack = 1.1f; d.rearTrack = 0.88f; d.rearWheelRadius = 0.255f;
        d.clearance = 0.15f; d.bumperFront = 0.2472f; d.bumperRear = 0.3035f; d.beltFront = 0.7094f; d.beltRear = 0.6688f;
        d.noseHeight = 0.5891f; d.cowlHeight = 0.7162f; d.deckHeight = 0.6723f; d.tailHeight = 0.678f;
        d.windshieldBase = 0.62f; d.roofFront = 1.2f; d.roofBack = 2.1f; d.backlightBase = 2.84f; d.tumblehome = 0.8065f;
        d.paints = {glm::vec3(0.698f, 0.8392f, 0.8588f), glm::vec3(0.0549f, 0.0588f, 0.0627f), glm::vec3(0.949f, 0.9373f, 0.8941f), glm::vec3(0.498f, 0.7098f, 0.6902f), glm::vec3(0.9098f, 0.7882f, 0.6275f), glm::vec3(0.6039f, 0.1765f, 0.1647f), glm::vec3(0.2471f, 0.4235f, 0.5608f), glm::vec3(0.7882f, 0.8392f, 0.7647f), glm::vec3(0.4196f, 0.4784f, 0.3529f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.3f, 0.4f, -0.22f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {};
        d.hinges = {{"door", {0.6925f, 0.6f, 0.6616f}, {0.2873f, -0.9578f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.7199f, 0.5455f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.3f, 0.8f, 0.28f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 520.0f; d.physics.engineTorque = 60.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5800.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 6.2f; d.physics.gearRatios = {1.0f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = -0.1f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.4f; d.physics.brakeTorque = 1000.0f;
        d.physics.dragCoefficient = 0.42f; d.physics.frontalArea = 1.4f; d.physics.frontGrip = 0.78f; d.physics.rearGrip = 0.78f;
        d.physics.suspensionTravel = 0.18f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Current (1994)
        CarDesign d;
        d.make = "Voltaic"; d.model = "Current"; d.slug = "voltaic-current"; d.year = 1994; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.62f; d.width = 1.84f; d.roofHeight = 1.7f; d.frontOverhang = 0.86f; d.wheelbase = 2.86f;
        d.wheelRadius = 0.32f; d.tyreWidth = 0.195f; d.rimRadius = 0.191f; d.frontTrack = 1.56f; d.rearTrack = 1.44f; d.rearWheelRadius = 0.32f;
        d.clearance = 0.14f; d.bumperFront = 0.2452f; d.bumperRear = 0.2705f; d.beltFront = 0.9302f; d.beltRear = 1.0f;
        d.noseHeight = 0.7113f; d.cowlHeight = 0.9516f; d.deckHeight = 1.02f; d.tailHeight = 1.02f;
        d.windshieldBase = 0.8f; d.roofFront = 1.8f; d.roofBack = 3.7f; d.backlightBase = 4.56f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.7216f, 0.7412f, 0.7608f), glm::vec3(0.0549f, 0.0549f, 0.0627f), glm::vec3(0.9529f, 0.9529f, 0.9451f), glm::vec3(0.1059f, 0.2275f, 0.3608f), glm::vec3(0.1843f, 0.3098f, 0.2275f), glm::vec3(0.4902f, 0.0941f, 0.1255f), glm::vec3(0.6549f, 0.6706f, 0.6863f), glm::vec3(0.3529f, 0.3725f, 0.4f), glm::vec3(0.7843f, 0.7059f, 0.5412f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.38f, 0.52f, -0.05f}; d.rearSeatZ = -0.75f; d.hasRearSeat = true;
        d.tailpipes = {};
        d.hinges = {{"door_front", {0.9415f, 0.6f, 1.2226f}, {0.1285f, -0.9917f, -0.0f}, 62.0f}, {"door_rear", {0.8991f, 0.6f, -1.25f}, {0.0f, -1.0f, 0.0f}, 0.0f, {0.13f, 0.0f, -1.122f}}, {"hood", {0.0f, 0.9193f, 1.4737f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.38f, 0.98f, 0.3f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1900.0f; d.physics.engineTorque = 260.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 11000.0f; d.physics.shiftUpRpm = 10600.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 8.8f; d.physics.gearRatios = {1.0f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.58f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.5f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.33f; d.physics.frontalArea = 2.8f; d.physics.frontGrip = 0.86f; d.physics.rearGrip = 0.86f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Arc (2024)
        CarDesign d;
        d.make = "Voltaic"; d.model = "Arc"; d.slug = "voltaic-arc"; d.year = 2024; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 4.92f; d.width = 1.96f; d.roofHeight = 1.4f; d.frontOverhang = 0.92f; d.wheelbase = 3.0f;
        d.wheelRadius = 0.36f; d.tyreWidth = 0.255f; d.rimRadius = 0.254f; d.frontTrack = 1.66f; d.rearTrack = 1.5f; d.rearWheelRadius = 0.36f;
        d.clearance = 0.13f; d.bumperFront = 0.2077f; d.bumperRear = 0.2539f; d.beltFront = 0.8063f; d.beltRear = 0.8552f;
        d.noseHeight = 0.6813f; d.cowlHeight = 0.8063f; d.deckHeight = 0.8687f; d.tailHeight = 0.8687f;
        d.windshieldBase = 1.2f; d.roofFront = 2.14f; d.roofBack = 3.7f; d.backlightBase = 4.8f; d.tumblehome = 0.7949f;
        d.paints = {glm::vec3(0.102f, 0.2f, 0.3216f), glm::vec3(0.0431f, 0.0431f, 0.0471f), glm::vec3(0.9647f, 0.9647f, 0.9569f), glm::vec3(0.7216f, 0.7373f, 0.7529f), glm::vec3(0.2902f, 0.3137f, 0.3451f), glm::vec3(0.1647f, 0.2431f, 0.3373f), glm::vec3(0.5412f, 0.102f, 0.1176f), glm::vec3(0.3373f, 0.3765f, 0.4196f), glm::vec3(0.8078f, 0.8275f, 0.8392f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.38f, 0.4f, -0.3f}; d.rearSeatZ = -1.28f; d.hasRearSeat = true;
        d.tailpipes = {};
        d.hinges = {{"door_front", {0.984f, 0.6f, 1.1017f}, {-0.0741f, -0.9259f, 0.3704f}, 62.0f}, {"door_rear", {0.9833f, 0.6f, -0.5583f}, {0.2683f, -0.8944f, 0.3578f}, 62.0f}, {"hood", {0.0f, 0.8156f, 0.9685f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8736f, -2.0727f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.38f, 0.86f, 0.06f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2150.0f; d.physics.engineTorque = 720.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 16000.0f; d.physics.shiftUpRpm = 15500.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 9.1f; d.physics.gearRatios = {1.0f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.46f; d.physics.centerOfMassForward = 0.0f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.75f; d.physics.brakeTorque = 3600.0f;
        d.physics.dragCoefficient = 0.21f; d.physics.frontalArea = 2.25f; d.physics.frontGrip = 1.04f; d.physics.rearGrip = 1.06f;
        d.physics.suspensionTravel = 0.14f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Komachi (1977)
        CarDesign d;
        d.make = "Sorano"; d.model = "Komachi"; d.slug = "sorano-komachi"; d.year = 1977; d.oneOff = true;
        d.style = BodyStyle::Hatchback; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 3.72f; d.width = 1.58f; d.roofHeight = 1.36f; d.frontOverhang = 0.68f; d.wheelbase = 2.3f;
        d.wheelRadius = 0.28f; d.tyreWidth = 0.155f; d.rimRadius = 0.165f; d.frontTrack = 1.32f; d.rearTrack = 1.3f; d.rearWheelRadius = 0.28f;
        d.clearance = 0.15f; d.bumperFront = 0.3104f; d.bumperRear = 0.3108f; d.beltFront = 0.7773f; d.beltRear = 0.8f;
        d.noseHeight = 0.6974f; d.cowlHeight = 0.8f; d.deckHeight = 0.8f; d.tailHeight = 0.8f;
        d.windshieldBase = 1.2f; d.roofFront = 1.66f; d.roofBack = 3.4f; d.backlightBase = 3.66f; d.tumblehome = 0.9143f;
        d.paints = {glm::vec3(0.8f, 0.502f, 0.1216f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.33f, 0.44f, -0.2f}; d.rearSeatZ = -0.9f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.3f, 0.22f, -1.84f), glm::vec3(-0.3f, 0.22f, -1.84f)};
        d.hinges = {{"door", {0.7965f, 0.6f, 0.5617f}, {0.2683f, -0.8944f, -0.3578f}, 62.0f}, {"hood", {0.0f, 0.804f, 0.6489f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8059f, -1.7418f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.33f, 0.88f, 0.14f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 820.0f; d.physics.engineTorque = 100.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6200.0f; d.physics.shiftUpRpm = 5800.0f; d.physics.shiftDownRpm = 2600.0f;
        d.physics.finalDrive = 4.11f; d.physics.gearRatios = {3.59f, 2.02f, 1.34f, 1.0f}; d.physics.drive = DriveLayout::FrontWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.48f; d.physics.centerOfMassForward = 0.24f; d.physics.frontSpringHz = 1.5f; d.physics.rearSpringHz = 1.55f; d.physics.brakeTorque = 1500.0f;
        d.physics.dragCoefficient = 0.4f; d.physics.frontalArea = 1.75f; d.physics.frontGrip = 0.84f; d.physics.rearGrip = 0.84f;
        d.physics.suspensionTravel = 0.18f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Kaze RS (2008)
        CarDesign d;
        d.make = "Sorano"; d.model = "Kaze RS"; d.slug = "sorano-kaze-rs"; d.year = 2008; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.46f; d.width = 1.9f; d.roofHeight = 1.3f; d.frontOverhang = 0.86f; d.wheelbase = 2.6f;
        d.wheelRadius = 0.31f; d.tyreWidth = 0.24f; d.rimRadius = 0.229f; d.frontTrack = 1.6f; d.rearTrack = 1.6f; d.rearWheelRadius = 0.312f;
        d.clearance = 0.09f; d.bumperFront = 0.1917f; d.bumperRear = 0.2231f; d.beltFront = 0.7403f; d.beltRear = 0.7733f;
        d.noseHeight = 0.6321f; d.cowlHeight = 0.7605f; d.deckHeight = 0.7927f; d.tailHeight = 0.7836f;
        d.windshieldBase = 1.52f; d.roofFront = 2.12f; d.roofBack = 3.3f; d.backlightBase = 4.06f; d.tumblehome = 0.8286f;
        d.paints = {glm::vec3(0.9294f, 0.9294f, 0.9216f), glm::vec3(0.0471f, 0.0471f, 0.051f), glm::vec3(0.9608f, 0.9608f, 0.9529f), glm::vec3(0.6235f, 0.6431f, 0.6588f), glm::vec3(0.2353f, 0.2549f, 0.2824f), glm::vec3(0.1137f, 0.1843f, 0.2902f), glm::vec3(0.4314f, 0.0784f, 0.0863f), glm::vec3(0.851f, 0.8392f, 0.8f), glm::vec3(0.1686f, 0.1686f, 0.1804f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.34f, -0.32f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.36f, 0.18f, -2.21f), glm::vec3(-0.36f, 0.18f, -2.21f)};
        d.hinges = {{"door", {0.9064f, 0.6f, 0.6117f}, {0.1455f, -0.9701f, -0.194f}, 62.0f}, {"hood", {0.0f, 0.7645f, 0.5182f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.7979f, -1.7299f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.36f, 0.84f, -0.04f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1240.0f; d.physics.engineTorque = 420.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 8000.0f; d.physics.shiftUpRpm = 7500.0f; d.physics.shiftDownRpm = 4200.0f;
        d.physics.finalDrive = 4.3f; d.physics.gearRatios = {3.32f, 1.9f, 1.31f, 1.0f, 0.76f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.44f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 2.1f; d.physics.rearSpringHz = 2.0f; d.physics.brakeTorque = 3000.0f;
        d.physics.dragCoefficient = 0.4f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 1.04f; d.physics.rearGrip = 0.92f;
        d.physics.suspensionTravel = 0.1f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Tenbin (1990)
        CarDesign d;
        d.make = "Sorano"; d.model = "Tenbin"; d.slug = "sorano-tenbin"; d.year = 1990; d.oneOff = true;
        d.style = BodyStyle::Pickup; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 3.39f; d.width = 1.39f; d.roofHeight = 1.8f; d.frontOverhang = 0.62f; d.wheelbase = 1.9f;
        d.wheelRadius = 0.265f; d.tyreWidth = 0.145f; d.rimRadius = 0.152f; d.frontTrack = 1.21f; d.rearTrack = 1.2f; d.rearWheelRadius = 0.265f;
        d.clearance = 0.19f; d.bumperFront = 0.3917f; d.bumperRear = 0.3784f; d.beltFront = 0.9823f; d.beltRear = 0.8334f;
        d.noseHeight = 0.9917f; d.cowlHeight = 0.9823f; d.deckHeight = 0.8334f; d.tailHeight = 0.7f;
        d.windshieldBase = 0.04f; d.roofFront = 0.3f; d.roofBack = 1.28f; d.backlightBase = 1.33f; d.tumblehome = 0.9118f;
        d.paints = {glm::vec3(0.9216f, 0.9216f, 0.902f), glm::vec3(0.0549f, 0.0549f, 0.0627f), glm::vec3(0.9529f, 0.9529f, 0.9451f), glm::vec3(0.1059f, 0.2275f, 0.3608f), glm::vec3(0.1843f, 0.3098f, 0.2275f), glm::vec3(0.4902f, 0.0941f, 0.1255f), glm::vec3(0.6549f, 0.6706f, 0.6863f), glm::vec3(0.3529f, 0.3725f, 0.4f), glm::vec3(0.7843f, 0.7059f, 0.5412f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.33f, 0.82f, 0.66f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.3f, 0.3f, -1.675f), glm::vec3(-0.3f, 0.3f, -1.675f)};
        d.hinges = {{"door", {0.6979f, 0.6f, 1.2967f}, {-0.0052f, -1.0f, -0.0f}, 62.0f}, {"steering", {0.33f, 1.08f, 1.02f}, {0.0f, 0.848f, -0.5299f}, 170.0f}};
        d.physics.mass = 720.0f; d.physics.engineTorque = 60.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5600.0f; d.physics.shiftDownRpm = 2500.0f;
        d.physics.finalDrive = 5.38f; d.physics.gearRatios = {4.08f, 2.35f, 1.53f, 1.0f, 0.86f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 3;
        d.physics.centerOfMassHeight = 0.62f; d.physics.centerOfMassForward = 0.3f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.9f; d.physics.brakeTorque = 1400.0f;
        d.physics.dragCoefficient = 0.5f; d.physics.frontalArea = 2.2f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.1f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Twelve-Fifty R (1997)
        CarDesign d;
        d.make = "Holloway Coachworks"; d.model = "Twelve-Fifty R"; d.slug = "holloway-coachworks-twelve-fifty-r"; d.year = 1997; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 3.96f; d.width = 1.8f; d.roofHeight = 1.1f; d.frontOverhang = 0.78f; d.wheelbase = 2.42f;
        d.wheelRadius = 0.32f; d.tyreWidth = 0.225f; d.rimRadius = 0.23f; d.frontTrack = 1.52f; d.rearTrack = 1.52f; d.rearWheelRadius = 0.33f;
        d.clearance = 0.1f; d.bumperFront = 0.1894f; d.bumperRear = 0.2235f; d.beltFront = 0.6593f; d.beltRear = 0.75f;
        d.noseHeight = 0.4733f; d.cowlHeight = 0.6623f; d.deckHeight = 0.75f; d.tailHeight = 0.722f;
        d.windshieldBase = 1.46f; d.roofFront = 1.66f; d.roofBack = 2.25f; d.backlightBase = 2.7f; d.tumblehome = 0.8857f;
        d.paints = {glm::vec3(0.502f, 0.502f, 0.502f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.32f, 0.335f, -0.16f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.3f, 0.24f, -1.96f), glm::vec3(-0.3f, 0.24f, -1.96f)};
        d.hinges = {{"door", {0.8634f, 0.6f, 0.4238f}, {0.1379f, -0.9196f, 0.3678f}, 62.0f}, {"hood", {0.0f, 0.6763f, 0.2692f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.32f, 0.6f, 0.02f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1150.0f; d.physics.engineTorque = 720.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 8800.0f; d.physics.shiftUpRpm = 8300.0f; d.physics.shiftDownRpm = 5000.0f;
        d.physics.finalDrive = 3.2f; d.physics.gearRatios = {3.08f, 2.19f, 1.68f, 1.35f, 1.12f, 0.96f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.36f; d.physics.centerOfMassForward = -0.14f; d.physics.frontSpringHz = 2.6f; d.physics.rearSpringHz = 2.7f; d.physics.brakeTorque = 4200.0f;
        d.physics.dragCoefficient = 0.42f; d.physics.frontalArea = 1.7f; d.physics.frontGrip = 1.25f; d.physics.rearGrip = 1.3f;
        d.physics.suspensionTravel = 0.08f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Twelve-Fifty (1952)
        CarDesign d;
        d.make = "Holloway Coachworks"; d.model = "Twelve-Fifty"; d.slug = "holloway-coachworks-twelve-fifty"; d.year = 1952; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.06f; d.width = 1.62f; d.roofHeight = 1.12f; d.frontOverhang = 0.74f; d.wheelbase = 2.4f;
        d.wheelRadius = 0.3f; d.tyreWidth = 0.15f; d.rimRadius = 0.19f; d.frontTrack = 1.3f; d.rearTrack = 1.32f; d.rearWheelRadius = 0.3f;
        d.clearance = 0.13f; d.bumperFront = 0.2709f; d.bumperRear = 0.2857f; d.beltFront = 0.72f; d.beltRear = 0.7369f;
        d.noseHeight = 0.5388f; d.cowlHeight = 0.7376f; d.deckHeight = 0.7513f; d.tailHeight = 0.7108f;
        d.windshieldBase = 1.66f; d.roofFront = 1.9f; d.roofBack = 2.45f; d.backlightBase = 2.9f; d.tumblehome = 0.875f;
        d.paints = {glm::vec3(0.502f, 0.502f, 0.502f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.32f, 0.335f, -0.1f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.3f, 0.24f, -2.01f), glm::vec3(-0.3f, 0.24f, -2.01f)};
        d.hinges = {{"door", {0.7937f, 0.6f, 0.332f}, {0.2683f, -0.8944f, -0.3578f}, 62.0f}, {"hood", {0.0f, 0.7437f, 0.239f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.764f, -1.2759f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.32f, 0.7f, 0.08f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1050.0f; d.physics.engineTorque = 260.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6800.0f; d.physics.shiftUpRpm = 6300.0f; d.physics.shiftDownRpm = 3200.0f;
        d.physics.finalDrive = 3.77f; d.physics.gearRatios = {3.2f, 1.98f, 1.32f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.46f; d.physics.centerOfMassForward = -0.02f; d.physics.frontSpringHz = 1.55f; d.physics.rearSpringHz = 1.6f; d.physics.brakeTorque = 1800.0f;
        d.physics.dragCoefficient = 0.44f; d.physics.frontalArea = 1.55f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.92f;
        d.physics.suspensionTravel = 0.12f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Spectre V12 (1977)
        CarDesign d;
        d.make = "Holloway Coachworks"; d.model = "Spectre V12"; d.slug = "holloway-coachworks-spectre-v12"; d.year = 1977; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.72f; d.width = 1.86f; d.roofHeight = 1.16f; d.frontOverhang = 0.98f; d.wheelbase = 2.56f;
        d.wheelRadius = 0.325f; d.tyreWidth = 0.225f; d.rimRadius = 0.19f; d.frontTrack = 1.52f; d.rearTrack = 1.54f; d.rearWheelRadius = 0.335f;
        d.clearance = 0.12f; d.bumperFront = 0.2293f; d.bumperRear = 0.2611f; d.beltFront = 0.7407f; d.beltRear = 0.7511f;
        d.noseHeight = 0.4985f; d.cowlHeight = 0.7489f; d.deckHeight = 0.7511f; d.tailHeight = 0.7528f;
        d.windshieldBase = 1.64f; d.roofFront = 2.36f; d.roofBack = 3.22f; d.backlightBase = 4.66f; d.tumblehome = 0.75f;
        d.paints = {glm::vec3(0.6196f, 0.6784f, 0.698f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.36f, 0.3f, -0.48f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.4f, 0.26f, -2.34f), glm::vec3(-0.4f, 0.26f, -2.34f)};
        d.hinges = {{"door", {0.932f, 0.6f, 0.6417f}, {0.3855f, -0.8567f, -0.3427f}, 62.0f}, {"hood", {0.0f, 0.7528f, 0.4284f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.36f, 0.72f, -0.22f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1580.0f; d.physics.engineTorque = 480.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 7600.0f; d.physics.shiftUpRpm = 7100.0f; d.physics.shiftDownRpm = 3600.0f;
        d.physics.finalDrive = 3.31f; d.physics.gearRatios = {2.94f, 1.94f, 1.4f, 1.08f, 0.84f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.44f; d.physics.centerOfMassForward = -0.1f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.8f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.34f; d.physics.frontalArea = 1.8f; d.physics.frontGrip = 0.98f; d.physics.rearGrip = 1.02f;
        d.physics.suspensionTravel = 0.12f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Voyager (1978)
        CarDesign d;
        d.make = "Kessick Motor Works"; d.model = "Voyager"; d.slug = "kessick-motor-works-voyager"; d.year = 1978; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 7.3f; d.width = 2.4f; d.roofHeight = 3.12f; d.frontOverhang = 1.0f; d.wheelbase = 4.3f;
        d.wheelRadius = 0.42f; d.tyreWidth = 0.225f; d.rimRadius = 0.23f; d.frontTrack = 1.96f; d.rearTrack = 1.82f; d.rearWheelRadius = 0.42f;
        d.clearance = 0.24f; d.bumperFront = 0.4575f; d.bumperRear = 0.4789f; d.beltFront = 1.0998f; d.beltRear = 1.16f;
        d.noseHeight = 1.0523f; d.cowlHeight = 1.0998f; d.deckHeight = 1.16f; d.tailHeight = 1.16f;
        d.windshieldBase = 0.4f; d.roofFront = 1.1f; d.roofBack = 7.2f; d.backlightBase = 7.25f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.9294f, 0.9216f, 0.8784f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.48f, 0.96f, 0.28f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.8f, 0.4f, -3.63f), glm::vec3(-0.8f, 0.4f, -3.63f)};
        d.hinges = {{"door", {1.1988f, 0.6f, 2.4619f}, {-0.1094f, -0.994f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.7112f, 3.8581f}, {1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.48f, 1.4f, 0.62f}, {0.0f, 0.766f, -0.6428f}, 170.0f}};
        d.physics.mass = 5400.0f; d.physics.engineTorque = 520.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4200.0f; d.physics.shiftUpRpm = 3900.0f; d.physics.shiftDownRpm = 1500.0f;
        d.physics.finalDrive = 5.13f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 1.1f; d.physics.centerOfMassForward = 0.0f; d.physics.frontSpringHz = 1.2f; d.physics.rearSpringHz = 1.4f; d.physics.brakeTorque = 3600.0f;
        d.physics.dragCoefficient = 0.7f; d.physics.frontalArea = 6.2f; d.physics.frontGrip = 0.74f; d.physics.rearGrip = 0.74f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 32.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Wayfarer (1973)
        CarDesign d;
        d.make = "Kessick Motor Works"; d.model = "Wayfarer"; d.slug = "kessick-motor-works-wayfarer"; d.year = 1973; d.oneOff = true;
        d.style = BodyStyle::Pickup; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.46f; d.width = 2.0f; d.roofHeight = 1.84f; d.frontOverhang = 0.9f; d.wheelbase = 3.33f;
        d.wheelRadius = 0.38f; d.tyreWidth = 0.215f; d.rimRadius = 0.205f; d.frontTrack = 1.65f; d.rearTrack = 1.64f; d.rearWheelRadius = 0.38f;
        d.clearance = 0.21f; d.bumperFront = 0.4573f; d.bumperRear = 0.4791f; d.beltFront = 1.0391f; d.beltRear = 1.0459f;
        d.noseHeight = 0.9385f; d.cowlHeight = 1.08f; d.deckHeight = 1.0705f; d.tailHeight = 1.0503f;
        d.windshieldBase = 1.52f; d.roofFront = 1.9f; d.roofBack = 2.74f; d.backlightBase = 2.84f; d.tumblehome = 0.8642f;
        d.paints = {glm::vec3(0.102f, 0.451f, 0.451f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.8f, 0.2f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.55f, 0.36f, -2.71f), glm::vec3(-0.55f, 0.36f, -2.71f)};
        d.hinges = {{"door", {1.0109f, 0.6f, 1.1397f}, {0.0385f, -0.9993f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.084f, 1.2189f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.38f, 1.1f, 0.46f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2800.0f; d.physics.engineTorque = 470.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4200.0f; d.physics.shiftUpRpm = 3900.0f; d.physics.shiftDownRpm = 1500.0f;
        d.physics.finalDrive = 4.1f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.96f; d.physics.centerOfMassForward = 0.04f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.7f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.62f; d.physics.frontalArea = 3.8f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Shoreline (1949)
        CarDesign d;
        d.make = "Kessick Motor Works"; d.model = "Shoreline"; d.slug = "kessick-motor-works-shoreline"; d.year = 1949; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.24f; d.width = 1.94f; d.roofHeight = 1.62f; d.frontOverhang = 0.86f; d.wheelbase = 3.02f;
        d.wheelRadius = 0.375f; d.tyreWidth = 0.185f; d.rimRadius = 0.19f; d.frontTrack = 1.48f; d.rearTrack = 1.5f; d.rearWheelRadius = 0.375f;
        d.clearance = 0.19f; d.bumperFront = 0.38f; d.bumperRear = 0.4f; d.beltFront = 0.9721f; d.beltRear = 0.99f;
        d.noseHeight = 0.844f; d.cowlHeight = 1.01f; d.deckHeight = 1.0004f; d.tailHeight = 1.0002f;
        d.windshieldBase = 1.98f; d.roofFront = 2.34f; d.roofBack = 5.04f; d.backlightBase = 5.1f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.1216f, 0.298f, 0.298f), glm::vec3(0.051f, 0.051f, 0.0549f), glm::vec3(0.1137f, 0.1647f, 0.2275f), glm::vec3(0.2314f, 0.1647f, 0.1333f), glm::vec3(0.1843f, 0.2275f, 0.1725f), glm::vec3(0.3529f, 0.1176f, 0.1176f), glm::vec3(0.4314f, 0.4157f, 0.3686f), glm::vec3(0.1373f, 0.149f, 0.1686f), glm::vec3(0.2902f, 0.2549f, 0.2118f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.39f, 0.56f, -0.06f}; d.rearSeatZ = -1.05f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.5f, 0.32f, -2.6f), glm::vec3(-0.5f, 0.32f, -2.6f)};
        d.hinges = {{"door_front", {0.9888f, 0.6f, 0.5897f}, {0.0148f, -0.9999f, -0.0f}, 62.0f}, {"door_rear", {0.9895f, 0.6f, -0.3582f}, {0.1483f, -0.9889f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.0138f, 0.5987f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.4f, 0.96f, 0.18f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1700.0f; d.physics.engineTorque = 300.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3800.0f; d.physics.shiftUpRpm = 3500.0f; d.physics.shiftDownRpm = 1400.0f;
        d.physics.finalDrive = 3.9f; d.physics.gearRatios = {2.82f, 1.61f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.66f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.2f; d.physics.rearSpringHz = 1.25f; d.physics.brakeTorque = 2200.0f;
        d.physics.dragCoefficient = 0.52f; d.physics.frontalArea = 2.5f; d.physics.frontGrip = 0.78f; d.physics.rearGrip = 0.78f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Brawler 440 (2009)
        CarDesign d;
        d.make = "Halden"; d.model = "Brawler 440"; d.slug = "halden-brawler-440"; d.year = 2009; d.oneOff = true;
        d.style = BodyStyle::Muscle; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.04f; d.width = 1.92f; d.roofHeight = 1.44f; d.frontOverhang = 0.96f; d.wheelbase = 3.05f;
        d.wheelRadius = 0.35f; d.tyreWidth = 0.255f; d.rimRadius = 0.255f; d.frontTrack = 1.6f; d.rearTrack = 1.62f; d.rearWheelRadius = 0.35f;
        d.clearance = 0.13f; d.bumperFront = 0.2919f; d.bumperRear = 0.314f; d.beltFront = 0.9197f; d.beltRear = 0.9456f;
        d.noseHeight = 0.7976f; d.cowlHeight = 0.9431f; d.deckHeight = 0.9456f; d.tailHeight = 0.9233f;
        d.windshieldBase = 1.76f; d.roofFront = 2.36f; d.roofBack = 3.58f; d.backlightBase = 4.3f; d.tumblehome = 0.7895f;
        d.paints = {glm::vec3(0.502f, 0.502f, 0.502f), glm::vec3(0.0471f, 0.0471f, 0.051f), glm::vec3(0.9608f, 0.9608f, 0.9529f), glm::vec3(0.6235f, 0.6431f, 0.6588f), glm::vec3(0.2353f, 0.2549f, 0.2824f), glm::vec3(0.1137f, 0.1843f, 0.2902f), glm::vec3(0.4314f, 0.0784f, 0.0863f), glm::vec3(0.851f, 0.8392f, 0.8f), glm::vec3(0.1686f, 0.1686f, 0.1804f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.44f, -0.3f}; d.rearSeatZ = -1.0f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.48f, 0.24f, -2.5f), glm::vec3(-0.48f, 0.24f, -2.5f)};
        d.hinges = {{"door", {0.9597f, 0.6f, 0.6421f}, {-0.0782f, -0.9776f, -0.1955f}, 62.0f}, {"hood", {0.0f, 0.9471f, 0.7484f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.9517f, -1.5347f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.38f, 0.9f, 0.0f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1720.0f; d.physics.engineTorque = 529.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5600.0f; d.physics.shiftDownRpm = 2400.0f;
        d.physics.finalDrive = 3.55f; d.physics.gearRatios = {3.66f, 2.43f, 1.69f, 1.32f, 1.0f, 0.65f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.52f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.75f; d.physics.brakeTorque = 3200.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 2.2f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.0f;
        d.physics.suspensionTravel = 0.14f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Lakeshore (1958)
        CarDesign d;
        d.make = "Halden"; d.model = "Lakeshore"; d.slug = "halden-lakeshore"; d.year = 1958; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.38f; d.width = 2.0f; d.roofHeight = 1.42f; d.frontOverhang = 0.94f; d.wheelbase = 3.02f;
        d.wheelRadius = 0.355f; d.tyreWidth = 0.2f; d.rimRadius = 0.19f; d.frontTrack = 1.53f; d.rearTrack = 1.52f; d.rearWheelRadius = 0.355f;
        d.clearance = 0.16f; d.bumperFront = 0.3165f; d.bumperRear = 0.3568f; d.beltFront = 0.865f; d.beltRear = 0.8814f;
        d.noseHeight = 0.784f; d.cowlHeight = 0.8835f; d.deckHeight = 0.8814f; d.tailHeight = 0.7713f;
        d.windshieldBase = 1.86f; d.roofFront = 2.32f; d.roofBack = 3.52f; d.backlightBase = 4.1f; d.tumblehome = 0.8f;
        d.paints = {glm::vec3(0.502f, 0.502f, 0.502f), glm::vec3(0.0549f, 0.0588f, 0.0627f), glm::vec3(0.949f, 0.9373f, 0.8941f), glm::vec3(0.498f, 0.7098f, 0.6902f), glm::vec3(0.9098f, 0.7882f, 0.6275f), glm::vec3(0.6039f, 0.1765f, 0.1647f), glm::vec3(0.2471f, 0.4235f, 0.5608f), glm::vec3(0.7882f, 0.8392f, 0.7647f), glm::vec3(0.4196f, 0.4784f, 0.3529f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.39f, 0.48f, -0.1f}; d.rearSeatZ = -0.98f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.58f, 0.28f, -2.67f), glm::vec3(-0.58f, 0.28f, -2.67f)};
        d.hinges = {{"door", {0.9992f, 0.6f, 0.6917f}, {0.4104f, -0.9119f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.8875f, 0.6384f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8862f, -1.4051f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.88f, 0.34f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1660.0f; d.physics.engineTorque = 474.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 3.36f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.55f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.25f; d.physics.rearSpringHz = 1.3f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.47f; d.physics.frontalArea = 2.3f; d.physics.frontGrip = 0.84f; d.physics.rearGrip = 0.84f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Brawler SX (1987)
        CarDesign d;
        d.make = "Halden"; d.model = "Brawler SX"; d.slug = "halden-brawler-sx"; d.year = 1987; d.oneOff = true;
        d.style = BodyStyle::Muscle; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 4.62f; d.width = 1.78f; d.roofHeight = 1.32f; d.frontOverhang = 0.96f; d.wheelbase = 2.56f;
        d.wheelRadius = 0.315f; d.tyreWidth = 0.215f; d.rimRadius = 0.19f; d.frontTrack = 1.5f; d.rearTrack = 1.5f; d.rearWheelRadius = 0.315f;
        d.clearance = 0.13f; d.bumperFront = 0.2905f; d.bumperRear = 0.2954f; d.beltFront = 0.7975f; d.beltRear = 0.8038f;
        d.noseHeight = 0.657f; d.cowlHeight = 0.8173f; d.deckHeight = 0.825f; d.tailHeight = 0.8228f;
        d.windshieldBase = 1.5f; d.roofFront = 2.1f; d.roofBack = 3.42f; d.backlightBase = 4.44f; d.tumblehome = 0.8108f;
        d.paints = {glm::vec3(0.502f, 0.502f, 0.502f), glm::vec3(0.0588f, 0.0588f, 0.0667f), glm::vec3(0.9569f, 0.9569f, 0.949f), glm::vec3(0.5569f, 0.1059f, 0.1216f), glm::vec3(0.149f, 0.1961f, 0.2902f), glm::vec3(0.7255f, 0.7373f, 0.7529f), glm::vec3(0.2941f, 0.3098f, 0.3294f), glm::vec3(0.4235f, 0.1647f, 0.1647f), glm::vec3(0.8431f, 0.8118f, 0.7216f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.4f, -0.3f}; d.rearSeatZ = -0.95f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.4f, 0.22f, -2.29f), glm::vec3(-0.4f, 0.22f, -2.29f)};
        d.hinges = {{"door", {0.8933f, 0.6f, 0.6917f}, {0.2683f, -0.8944f, -0.3578f}, 62.0f}, {"hood", {0.0f, 0.8212f, 0.798f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.36f, 0.86f, -0.04f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 1420.0f; d.physics.engineTorque = 407.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 5200.0f; d.physics.shiftUpRpm = 4800.0f; d.physics.shiftDownRpm = 2000.0f;
        d.physics.finalDrive = 3.08f; d.physics.gearRatios = {3.35f, 1.93f, 1.29f, 1.0f, 0.68f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.55f; d.physics.rearSpringHz = 1.55f; d.physics.brakeTorque = 2400.0f;
        d.physics.dragCoefficient = 0.38f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.92f;
        d.physics.suspensionTravel = 0.14f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Sovereign Stretch (1989)
        CarDesign d;
        d.make = "Calloway"; d.model = "Sovereign Stretch"; d.slug = "calloway-sovereign-stretch"; d.year = 1989; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 7.42f; d.width = 1.98f; d.roofHeight = 1.44f; d.frontOverhang = 1.06f; d.wheelbase = 4.98f;
        d.wheelRadius = 0.355f; d.tyreWidth = 0.205f; d.rimRadius = 0.19f; d.frontTrack = 1.58f; d.rearTrack = 1.57f; d.rearWheelRadius = 0.355f;
        d.clearance = 0.15f; d.bumperFront = 0.2936f; d.bumperRear = 0.3115f; d.beltFront = 0.86f; d.beltRear = 0.86f;
        d.noseHeight = 0.812f; d.cowlHeight = 0.88f; d.deckHeight = 0.8734f; d.tailHeight = 0.8705f;
        d.windshieldBase = 1.92f; d.roofFront = 2.48f; d.roofBack = 6.4f; d.backlightBase = 6.66f; d.tumblehome = 0.8642f;
        d.paints = {glm::vec3(0.902f, 0.902f, 0.8784f), glm::vec3(0.0588f, 0.0588f, 0.0667f), glm::vec3(0.9569f, 0.9569f, 0.949f), glm::vec3(0.5569f, 0.1059f, 0.1216f), glm::vec3(0.149f, 0.1961f, 0.2902f), glm::vec3(0.7255f, 0.7373f, 0.7529f), glm::vec3(0.2941f, 0.3098f, 0.3294f), glm::vec3(0.4235f, 0.1647f, 0.1647f), glm::vec3(0.8431f, 0.8118f, 0.7216f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.52f, -0.28f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.5f, 0.26f, -3.69f), glm::vec3(-0.5f, 0.26f, -3.69f)};
        d.hinges = {{"door_front", {0.9943f, 0.6f, 1.6117f}, {-0.0782f, -0.9776f, 0.1955f}, 62.0f}, {"door_rear", {0.9943f, 0.6f, -1.1483f}, {0.0019f, -1.0f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.884f, 1.599f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8771f, -2.8026f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.94f, -0.02f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2900.0f; d.physics.engineTorque = 400.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4400.0f; d.physics.shiftUpRpm = 4000.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 3.42f; d.physics.gearRatios = {2.74f, 1.57f, 1.0f, 0.7f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.6f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 1.15f; d.physics.rearSpringHz = 1.2f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.4f; d.physics.frontalArea = 2.5f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Sovereign Eight (1938)
        CarDesign d;
        d.make = "Calloway"; d.model = "Sovereign Eight"; d.slug = "calloway-sovereign-eight"; d.year = 1938; d.oneOff = true;
        d.style = BodyStyle::Sedan; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.56f; d.width = 1.98f; d.roofHeight = 1.72f; d.frontOverhang = 0.84f; d.wheelbase = 3.56f;
        d.wheelRadius = 0.395f; d.tyreWidth = 0.175f; d.rimRadius = 0.205f; d.frontTrack = 1.5f; d.rearTrack = 1.54f; d.rearWheelRadius = 0.395f;
        d.clearance = 0.22f; d.bumperFront = 0.5f; d.bumperRear = 0.54f; d.beltFront = 1.12f; d.beltRear = 1.1095f;
        d.noseHeight = 1.165f; d.cowlHeight = 1.17f; d.deckHeight = 1.142f; d.tailHeight = 1.05f;
        d.windshieldBase = 2.24f; d.roofFront = 2.4f; d.roofBack = 4.44f; d.backlightBase = 4.7f; d.tumblehome = 0.8684f;
        d.paints = {glm::vec3(0.0392f, 0.0392f, 0.051f), glm::vec3(0.051f, 0.051f, 0.0549f), glm::vec3(0.1137f, 0.1647f, 0.2275f), glm::vec3(0.2314f, 0.1647f, 0.1333f), glm::vec3(0.1843f, 0.2275f, 0.1725f), glm::vec3(0.3529f, 0.1176f, 0.1176f), glm::vec3(0.4314f, 0.4157f, 0.3686f), glm::vec3(0.1373f, 0.149f, 0.1686f), glm::vec3(0.2902f, 0.2549f, 0.2118f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.36f, 0.86f, -0.3f}; d.rearSeatZ = -1.4f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.42f, 0.38f, -2.76f), glm::vec3(-0.42f, 0.38f, -2.76f)};
        d.hinges = {{"hood", {0.0f, 1.17f, 0.0f}, {0.0f, 0.0f, 1.0f}, 40.0f}, {"door_front", {0.819f, 0.6f, -0.3222f}, {0.0782f, 0.9776f, -0.1955f}, 62.0f}, {"door_rear", {0.8195f, 0.6f, -0.3183f}, {-0.0741f, -0.9259f, -0.3704f}, 62.0f}, {"steering", {0.36f, 1.1f, -0.08f}, {0.0f, 0.5878f, -0.809f}, 170.0f}};
        d.physics.mass = 2400.0f; d.physics.engineTorque = 390.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3600.0f; d.physics.shiftUpRpm = 3300.0f; d.physics.shiftDownRpm = 1300.0f;
        d.physics.finalDrive = 4.31f; d.physics.gearRatios = {2.47f, 1.53f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.7f; d.physics.centerOfMassForward = 0.04f; d.physics.frontSpringHz = 1.15f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 2200.0f;
        d.physics.dragCoefficient = 0.62f; d.physics.frontalArea = 2.8f; d.physics.frontGrip = 0.74f; d.physics.rearGrip = 0.74f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 24.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Regatta (1971)
        CarDesign d;
        d.make = "Calloway"; d.model = "Regatta"; d.slug = "calloway-regatta"; d.year = 1971; d.oneOff = true;
        d.style = BodyStyle::Coupe; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.86f; d.width = 2.03f; d.roofHeight = 1.37f; d.frontOverhang = 1.08f; d.wheelbase = 3.22f;
        d.wheelRadius = 0.37f; d.tyreWidth = 0.215f; d.rimRadius = 0.19f; d.frontTrack = 1.64f; d.rearTrack = 1.63f; d.rearWheelRadius = 0.37f;
        d.clearance = 0.15f; d.bumperFront = 0.3508f; d.bumperRear = 0.371f; d.beltFront = 0.8749f; d.beltRear = 0.8702f;
        d.noseHeight = 0.7986f; d.cowlHeight = 0.8889f; d.deckHeight = 0.8754f; d.tailHeight = 0.852f;
        d.windshieldBase = 2.3f; d.roofFront = 2.92f; d.roofBack = 3.98f; d.backlightBase = 4.56f; d.tumblehome = 0.825f;
        d.paints = {glm::vec3(0.3608f, 0.051f, 0.0784f), glm::vec3(0.0667f, 0.0667f, 0.0745f), glm::vec3(0.9333f, 0.9176f, 0.8784f), glm::vec3(0.7098f, 0.3961f, 0.1137f), glm::vec3(0.4196f, 0.4902f, 0.1647f), glm::vec3(0.7804f, 0.6118f, 0.1686f), glm::vec3(0.1765f, 0.2902f, 0.4314f), glm::vec3(0.4784f, 0.1647f, 0.1255f), glm::vec3(0.6118f, 0.5608f, 0.4706f)}; d.metallicShare = 1.0f;
        d.driverHips = {0.38f, 0.52f, -0.42f}; d.rearSeatZ = -1.3f; d.hasRearSeat = true;
        d.tailpipes = {glm::vec3(0.52f, 0.28f, -2.91f), glm::vec3(-0.52f, 0.28f, -2.91f)};
        d.hinges = {{"door", {1.0175f, 0.6f, 0.5317f}, {0.1483f, -0.9889f, -0.0f}, 62.0f}, {"hood", {0.0f, 0.8925f, 0.4583f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"trunk", {0.0f, 0.8791f, -1.4444f}, {1.0f, 0.0f, 0.0f}, 70.0f}, {"steering", {0.4f, 0.93f, -0.06f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2350.0f; d.physics.engineTorque = 680.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4400.0f; d.physics.shiftUpRpm = 4000.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 2.94f; d.physics.gearRatios = {2.48f, 1.48f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.56f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.1f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.48f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Wrecker (1946)
        CarDesign d;
        d.make = "Garland"; d.model = "Wrecker"; d.slug = "garland-wrecker"; d.year = 1946; d.oneOff = true;
        d.style = BodyStyle::Pickup; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 5.74f; d.width = 2.0f; d.roofHeight = 2.1f; d.frontOverhang = 0.96f; d.wheelbase = 3.4f;
        d.wheelRadius = 0.455f; d.tyreWidth = 0.2f; d.rimRadius = 0.255f; d.frontTrack = 1.58f; d.rearTrack = 1.64f; d.rearWheelRadius = 0.455f;
        d.clearance = 0.26f; d.bumperFront = 0.55f; d.bumperRear = 0.6596f; d.beltFront = 1.2463f; d.beltRear = 1.26f;
        d.noseHeight = 1.17f; d.cowlHeight = 1.3167f; d.deckHeight = 1.26f; d.tailHeight = 1.11f;
        d.windshieldBase = 1.92f; d.roofFront = 2.14f; d.roofBack = 2.96f; d.backlightBase = 3.01f; d.tumblehome = 0.9286f;
        d.paints = {glm::vec3(0.102f, 0.2f, 0.1412f), glm::vec3(0.051f, 0.051f, 0.0549f), glm::vec3(0.1137f, 0.1647f, 0.2275f), glm::vec3(0.2314f, 0.1647f, 0.1333f), glm::vec3(0.1843f, 0.2275f, 0.1725f), glm::vec3(0.3529f, 0.1176f, 0.1176f), glm::vec3(0.4314f, 0.4157f, 0.3686f), glm::vec3(0.1373f, 0.149f, 0.1686f), glm::vec3(0.2902f, 0.2549f, 0.2118f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 1.02f, 0.17f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.5f, 0.46f, -2.85f), glm::vec3(-0.5f, 0.46f, -2.85f)};
        d.hinges = {{"door", {0.8341f, 0.6f, 0.8315f}, {-0.0034f, -1.0f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.3231f, 0.959f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.38f, 1.38f, 0.5f}, {0.0f, 0.7193f, -0.6947f}, 170.0f}};
        d.physics.mass = 3200.0f; d.physics.engineTorque = 420.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3600.0f; d.physics.shiftUpRpm = 3300.0f; d.physics.shiftDownRpm = 1300.0f;
        d.physics.finalDrive = 5.43f; d.physics.gearRatios = {6.4f, 3.09f, 1.69f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.86f; d.physics.centerOfMassForward = 0.22f; d.physics.frontSpringHz = 1.4f; d.physics.rearSpringHz = 1.7f; d.physics.brakeTorque = 2600.0f;
        d.physics.dragCoefficient = 0.7f; d.physics.frontalArea = 3.6f; d.physics.frontGrip = 0.78f; d.physics.rearGrip = 0.78f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 22.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Ambulance (1959)
        CarDesign d;
        d.make = "Garland"; d.model = "Ambulance"; d.slug = "garland-ambulance"; d.year = 1959; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = false; d.convertible = false; d.bed = false;
        d.length = 5.92f; d.width = 2.03f; d.roofHeight = 1.86f; d.frontOverhang = 0.98f; d.wheelbase = 3.45f;
        d.wheelRadius = 0.375f; d.tyreWidth = 0.2f; d.rimRadius = 0.19f; d.frontTrack = 1.6f; d.rearTrack = 1.58f; d.rearWheelRadius = 0.375f;
        d.clearance = 0.19f; d.bumperFront = 0.3565f; d.bumperRear = 0.3919f; d.beltFront = 1.04f; d.beltRear = 1.0419f;
        d.noseHeight = 0.9299f; d.cowlHeight = 1.0699f; d.deckHeight = 1.0602f; d.tailHeight = 1.0605f;
        d.windshieldBase = 1.92f; d.roofFront = 2.34f; d.roofBack = 5.8f; d.backlightBase = 5.85f; d.tumblehome = 0.9302f;
        d.paints = {glm::vec3(0.902f, 0.902f, 0.8784f), glm::vec3(0.0549f, 0.0588f, 0.0627f), glm::vec3(0.949f, 0.9373f, 0.8941f), glm::vec3(0.498f, 0.7098f, 0.6902f), glm::vec3(0.9098f, 0.7882f, 0.6275f), glm::vec3(0.6039f, 0.1765f, 0.1647f), glm::vec3(0.2471f, 0.4235f, 0.5608f), glm::vec3(0.7882f, 0.8392f, 0.7647f), glm::vec3(0.4196f, 0.4784f, 0.3529f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.38f, 0.56f, 0.02f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.5f, 0.3f, -2.94f), glm::vec3(-0.5f, 0.3f, -2.94f)};
        d.hinges = {{"door_front", {1.02f, 0.6f, 0.9217f}, {0.0215f, -0.9998f, -0.0f}, 62.0f}, {"door_rear", {1.0191f, 0.6f, -0.1583f}, {-0.0782f, -0.9776f, -0.1955f}, 62.0f}, {"hood", {0.0f, 1.0739f, 0.9788f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.4f, 1.04f, 0.34f}, {0.0f, 0.5f, -0.866f}, 170.0f}};
        d.physics.mass = 2600.0f; d.physics.engineTorque = 440.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 4400.0f; d.physics.shiftUpRpm = 4000.0f; d.physics.shiftDownRpm = 1600.0f;
        d.physics.finalDrive = 3.36f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.74f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.2f; d.physics.rearSpringHz = 1.3f; d.physics.brakeTorque = 2600.0f;
        d.physics.dragCoefficient = 0.52f; d.physics.frontalArea = 3.2f; d.physics.frontGrip = 0.8f; d.physics.rearGrip = 0.8f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
    { // Step Van (1985)
        CarDesign d;
        d.make = "Garland"; d.model = "Step Van"; d.slug = "garland-step-van"; d.year = 1985; d.oneOff = true;
        d.style = BodyStyle::SUV; d.twoDoors = true; d.convertible = false; d.bed = false;
        d.length = 6.4f; d.width = 2.3f; d.roofHeight = 2.78f; d.frontOverhang = 0.98f; d.wheelbase = 3.81f;
        d.wheelRadius = 0.385f; d.tyreWidth = 0.215f; d.rimRadius = 0.205f; d.frontTrack = 1.86f; d.rearTrack = 1.7f; d.rearWheelRadius = 0.385f;
        d.clearance = 0.24f; d.bumperFront = 0.457f; d.bumperRear = 0.44f; d.beltFront = 1.1805f; d.beltRear = 1.2f;
        d.noseHeight = 1.1006f; d.cowlHeight = 1.1806f; d.deckHeight = 1.2f; d.tailHeight = 1.2f;
        d.windshieldBase = 0.56f; d.roofFront = 0.74f; d.roofBack = 6.34f; d.backlightBase = 6.39f; d.tumblehome = 0.95f;
        d.paints = {glm::vec3(0.949f, 0.9294f, 0.8588f), glm::vec3(0.0588f, 0.0588f, 0.0667f), glm::vec3(0.9569f, 0.9569f, 0.949f), glm::vec3(0.5569f, 0.1059f, 0.1216f), glm::vec3(0.149f, 0.1961f, 0.2902f), glm::vec3(0.7255f, 0.7373f, 0.7529f), glm::vec3(0.2941f, 0.3098f, 0.3294f), glm::vec3(0.4235f, 0.1647f, 0.1647f), glm::vec3(0.8431f, 0.8118f, 0.7216f)}; d.metallicShare = 0.0f;
        d.driverHips = {0.44f, 1.02f, 0.3f}; d.rearSeatZ = 0.0f; d.hasRearSeat = false;
        d.tailpipes = {glm::vec3(0.7f, 0.4f, -3.18f), glm::vec3(-0.7f, 0.4f, -3.18f)};
        d.hinges = {{"door", {1.1528f, 0.6f, 2.3599f}, {-0.0022f, -1.0f, -0.0f}, 62.0f}, {"hood", {0.0f, 1.1845f, 2.6287f}, {-1.0f, 0.0f, 0.0f}, 52.0f}, {"steering", {0.44f, 1.4f, 0.62f}, {0.0f, 0.848f, -0.5299f}, 170.0f}};
        d.physics.mass = 4300.0f; d.physics.engineTorque = 560.0f; d.physics.idleRpm = 700.0f; d.physics.redlineRpm = 3800.0f; d.physics.shiftUpRpm = 3500.0f; d.physics.shiftDownRpm = 1400.0f;
        d.physics.finalDrive = 4.88f; d.physics.gearRatios = {3.11f, 2.22f, 1.55f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Diesel; d.cylinders = 8;
        d.physics.centerOfMassHeight = 1.02f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.3f; d.physics.rearSpringHz = 1.5f; d.physics.brakeTorque = 3000.0f;
        d.physics.dragCoefficient = 0.72f; d.physics.frontalArea = 5.6f; d.physics.frontGrip = 0.76f; d.physics.rearGrip = 0.76f;
        d.physics.suspensionTravel = 0.16f; d.physics.maxSteerDegrees = 34.0f; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }
