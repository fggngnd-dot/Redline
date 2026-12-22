// Written by tools/cars/custom/catalogue.py: change the table there, not this.
    { // Ashcombe Vesper GT8
        CarDesign d;
        d.make = "Ashcombe"; d.model = "Vesper GT8"; d.slug = "ashcombe-vesper-gt8"; d.year = 2014; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1610.0f; d.physics.engineTorque = 685.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7000.0f; d.physics.shiftUpRpm = 6600.0f; d.physics.shiftDownRpm = 3000.0f;
        d.physics.finalDrive = 2.93f; d.physics.gearRatios = {4.71f, 3.14f, 2.11f, 1.67f, 1.29f, 1.0f, 0.84f, 0.67f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.46f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 1.85f; d.physics.rearSpringHz = 1.9f; d.physics.brakeTorque = 3300.0f;
        d.physics.dragCoefficient = 0.34f; d.physics.frontalArea = 2.1f; d.physics.frontGrip = 1.08f; d.physics.rearGrip = 1.12f; d.physics.suspensionTravel = 0.1188f;
        list.push_back(std::move(d));
    }
    { // Valdoro Kestrel V10
        CarDesign d;
        d.make = "Valdoro"; d.model = "Kestrel V10"; d.slug = "valdoro-kestrel-v10"; d.year = 2012; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1520.0f; d.physics.engineTorque = 560.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 8500.0f; d.physics.shiftUpRpm = 8100.0f; d.physics.shiftDownRpm = 4300.0f;
        d.physics.finalDrive = 4.1f; d.physics.gearRatios = {3.13f, 2.18f, 1.63f, 1.29f, 1.03f, 0.84f, 0.69f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 10;
        d.physics.centerOfMassHeight = 0.42f; d.physics.centerOfMassForward = -0.14f; d.physics.frontSpringHz = 2.05f; d.physics.rearSpringHz = 2.15f; d.physics.brakeTorque = 3600.0f;
        d.physics.dragCoefficient = 0.35f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 1.12f; d.physics.rearGrip = 1.18f; d.physics.suspensionTravel = 0.1038f;
        list.push_back(std::move(d));
    }
    { // Falke 6R
        CarDesign d;
        d.make = "Falke"; d.model = "6R"; d.slug = "falke-6r"; d.year = 2022; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1470.0f; d.physics.engineTorque = 470.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 9000.0f; d.physics.shiftUpRpm = 8500.0f; d.physics.shiftDownRpm = 4600.0f;
        d.physics.finalDrive = 3.75f; d.physics.gearRatios = {3.75f, 2.38f, 1.72f, 1.34f, 1.11f, 0.96f, 0.84f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Flat6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.43f; d.physics.centerOfMassForward = -0.24f; d.physics.frontSpringHz = 2.05f; d.physics.rearSpringHz = 2.2f; d.physics.brakeTorque = 3500.0f;
        d.physics.dragCoefficient = 0.34f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 1.12f; d.physics.rearGrip = 1.2f; d.physics.suspensionTravel = 0.1013f;
        list.push_back(std::move(d));
    }
    { // Kazehara Ronin GTR-6
        CarDesign d;
        d.make = "Kazehara"; d.model = "Ronin GTR-6"; d.slug = "kazehara-ronin-gtr-6"; d.year = 1995; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1560.0f; d.physics.engineTorque = 640.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7400.0f; d.physics.shiftUpRpm = 7000.0f; d.physics.shiftDownRpm = 3500.0f;
        d.physics.finalDrive = 3.27f; d.physics.gearRatios = {3.83f, 2.36f, 1.69f, 1.31f, 1.0f, 0.79f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.47f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.75f; d.physics.rearSpringHz = 1.75f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.33f; d.physics.frontalArea = 2.0f; d.physics.frontGrip = 1.04f; d.physics.rearGrip = 1.08f; d.physics.suspensionTravel = 0.1311f;
        list.push_back(std::move(d));
    }
    { // Redfield Mustero 68
        CarDesign d;
        d.make = "Redfield"; d.model = "Mustero 68"; d.slug = "redfield-mustero-68"; d.year = 1968; d.oneOff = d.custom = true;
        d.style = BodyStyle::Muscle; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1520.0f; d.physics.engineTorque = 579.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 5800.0f; d.physics.shiftUpRpm = 5400.0f; d.physics.shiftDownRpm = 2400.0f;
        d.physics.finalDrive = 3.25f; d.physics.gearRatios = {2.32f, 1.69f, 1.29f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.52f; d.physics.centerOfMassForward = 0.12f; d.physics.frontSpringHz = 1.45f; d.physics.rearSpringHz = 1.4f; d.physics.brakeTorque = 2300.0f;
        d.physics.dragCoefficient = 0.46f; d.physics.frontalArea = 2.1f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.94f; d.physics.suspensionTravel = 0.1682f;
        list.push_back(std::move(d));
    }
    { // Harlan Hexen WB
        CarDesign d;
        d.make = "Harlan"; d.model = "Hexen WB"; d.slug = "harlan-hexen-wb"; d.year = 2018; d.oneOff = d.custom = true;
        d.style = BodyStyle::Muscle; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2030.0f; d.physics.engineTorque = 881.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6200.0f; d.physics.shiftUpRpm = 5900.0f; d.physics.shiftDownRpm = 2500.0f;
        d.physics.finalDrive = 2.62f; d.physics.gearRatios = {4.71f, 3.14f, 2.1f, 1.67f, 1.29f, 1.0f, 0.84f, 0.67f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.53f; d.physics.centerOfMassForward = 0.14f; d.physics.frontSpringHz = 1.65f; d.physics.rearSpringHz = 1.65f; d.physics.brakeTorque = 3400.0f;
        d.physics.dragCoefficient = 0.38f; d.physics.frontalArea = 2.35f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.04f; d.physics.suspensionTravel = 0.1413f;
        list.push_back(std::move(d));
    }
    { // Montresca Volpe HF4
        CarDesign d;
        d.make = "Montresca"; d.model = "Volpe HF4"; d.slug = "montresca-volpe-hf4"; d.year = 1988; d.oneOff = d.custom = true;
        d.style = BodyStyle::Hatchback; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1300.0f; d.physics.engineTorque = 314.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6700.0f; d.physics.shiftUpRpm = 6300.0f; d.physics.shiftDownRpm = 3000.0f;
        d.physics.finalDrive = 3.11f; d.physics.gearRatios = {3.5f, 2.18f, 1.52f, 1.16f, 0.92f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = 0.2f; d.physics.frontSpringHz = 1.75f; d.physics.rearSpringHz = 1.75f; d.physics.brakeTorque = 2300.0f;
        d.physics.dragCoefficient = 0.41f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.0f; d.physics.suspensionTravel = 0.1311f;
        list.push_back(std::move(d));
    }
    { // Hartwin Baron S8
        CarDesign d;
        d.make = "Hartwin"; d.model = "Baron S8"; d.slug = "hartwin-baron-s8"; d.year = 2020; d.oneOff = d.custom = true;
        d.style = BodyStyle::Sedan; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1930.0f; d.physics.engineTorque = 750.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7200.0f; d.physics.shiftUpRpm = 6800.0f; d.physics.shiftDownRpm = 2900.0f;
        d.physics.finalDrive = 3.15f; d.physics.gearRatios = {5.0f, 3.2f, 2.14f, 1.72f, 1.31f, 1.0f, 0.82f, 0.64f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.75f; d.physics.rearSpringHz = 1.8f; d.physics.brakeTorque = 3600.0f;
        d.physics.dragCoefficient = 0.33f; d.physics.frontalArea = 2.35f; d.physics.frontGrip = 1.08f; d.physics.rearGrip = 1.1f; d.physics.suspensionTravel = 0.1267f;
        list.push_back(std::move(d));
    }
    { // Voltra E-One
        CarDesign d;
        d.make = "Voltra"; d.model = "E-One"; d.slug = "voltra-e-one"; d.year = 2022; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2150.0f; d.physics.engineTorque = 1360.0f; d.physics.idleRpm = 0.0f; d.physics.redlineRpm = 16500.0f; d.physics.shiftUpRpm = 16000.0f; d.physics.shiftDownRpm = 100.0f;
        d.physics.finalDrive = 3.6f; d.physics.gearRatios = {2.0f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::Electric; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.38f; d.physics.centerOfMassForward = -0.02f; d.physics.frontSpringHz = 2.0f; d.physics.rearSpringHz = 2.1f; d.physics.brakeTorque = 4200.0f;
        d.physics.dragCoefficient = 0.3f; d.physics.frontalArea = 2.1f; d.physics.frontGrip = 1.16f; d.physics.rearGrip = 1.2f; d.physics.suspensionTravel = 0.1063f;
        list.push_back(std::move(d));
    }
    { // Serafino V12
        CarDesign d;
        d.make = "Serafino"; d.model = "V12"; d.slug = "serafino-v12"; d.year = 2014; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1450.0f; d.physics.engineTorque = 1000.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6200.0f; d.physics.shiftUpRpm = 5900.0f; d.physics.shiftDownRpm = 2600.0f;
        d.physics.finalDrive = 2.84f; d.physics.gearRatios = {3.08f, 2.08f, 1.48f, 1.15f, 0.94f, 0.78f, 0.65f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.4f; d.physics.centerOfMassForward = -0.14f; d.physics.frontSpringHz = 2.05f; d.physics.rearSpringHz = 2.15f; d.physics.brakeTorque = 3800.0f;
        d.physics.dragCoefficient = 0.34f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 1.14f; d.physics.rearGrip = 1.2f; d.physics.suspensionTravel = 0.1038f;
        list.push_back(std::move(d));
    }
    { // Redfield Dustwolf R
        CarDesign d;
        d.make = "Redfield"; d.model = "Dustwolf R"; d.slug = "redfield-dustwolf-r"; d.year = 2020; d.oneOff = d.custom = true;
        d.style = BodyStyle::Pickup; d.bed = true;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2650.0f; d.physics.engineTorque = 691.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5600.0f; d.physics.shiftDownRpm = 2200.0f;
        d.physics.finalDrive = 4.1f; d.physics.gearRatios = {4.7f, 2.99f, 2.15f, 1.8f, 1.52f, 1.28f, 1.0f, 0.85f, 0.69f, 0.64f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V6; d.cylinders = 6;
        d.physics.centerOfMassHeight = 0.8f; d.physics.centerOfMassForward = 0.2f; d.physics.frontSpringHz = 1.35f; d.physics.rearSpringHz = 1.4f; d.physics.brakeTorque = 4000.0f;
        d.physics.dragCoefficient = 0.5f; d.physics.frontalArea = 3.7f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.92f; d.physics.suspensionTravel = 0.1768f;
        list.push_back(std::move(d));
    }
    { // Nordlund Kodiak 4x4
        CarDesign d;
        d.make = "Nordlund"; d.model = "Kodiak 4x4"; d.slug = "nordlund-kodiak-4x4"; d.year = 2019; d.oneOff = d.custom = true;
        d.style = BodyStyle::SUV; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2560.0f; d.physics.engineTorque = 850.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6500.0f; d.physics.shiftUpRpm = 6100.0f; d.physics.shiftDownRpm = 2500.0f;
        d.physics.finalDrive = 3.27f; d.physics.gearRatios = {5.35f, 3.24f, 2.25f, 1.64f, 1.21f, 1.0f, 0.87f, 0.72f, 0.6f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.68f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.5f; d.physics.rearSpringHz = 1.55f; d.physics.brakeTorque = 3900.0f;
        d.physics.dragCoefficient = 0.54f; d.physics.frontalArea = 3.35f; d.physics.frontGrip = 0.88f; d.physics.rearGrip = 0.9f; d.physics.suspensionTravel = 0.1534f;
        list.push_back(std::move(d));
    }
    { // Valdoro Tauron SV
        CarDesign d;
        d.make = "Valdoro"; d.model = "Tauron SV"; d.slug = "valdoro-tauron-sv"; d.year = 2022; d.oneOff = d.custom = true;
        d.style = BodyStyle::SUV; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2200.0f; d.physics.engineTorque = 850.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6800.0f; d.physics.shiftUpRpm = 6400.0f; d.physics.shiftDownRpm = 2700.0f;
        d.physics.finalDrive = 3.4f; d.physics.gearRatios = {5.0f, 3.2f, 2.14f, 1.72f, 1.32f, 1.0f, 0.82f, 0.64f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.62f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.75f; d.physics.brakeTorque = 4000.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 2.75f; d.physics.frontGrip = 1.06f; d.physics.rearGrip = 1.08f; d.physics.suspensionTravel = 0.1311f;
        list.push_back(std::move(d));
    }
    { // Corliss La Reina 64
        CarDesign d;
        d.make = "Corliss"; d.model = "La Reina 64"; d.slug = "corliss-la-reina-64"; d.year = 1964; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1700.0f; d.physics.engineTorque = 488.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 5200.0f; d.physics.shiftUpRpm = 4800.0f; d.physics.shiftDownRpm = 1900.0f;
        d.physics.finalDrive = 3.36f; d.physics.gearRatios = {1.82f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = 0.1f; d.physics.frontSpringHz = 1.1f; d.physics.rearSpringHz = 1.1f; d.physics.brakeTorque = 2200.0f;
        d.physics.dragCoefficient = 0.48f; d.physics.frontalArea = 2.35f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.82f; d.physics.suspensionTravel = 0.2554f;
        list.push_back(std::move(d));
    }
    { // Redfield Coyle 32
        CarDesign d;
        d.make = "Redfield"; d.model = "Coyle 32"; d.slug = "redfield-coyle-32"; d.year = 1932; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1180.0f; d.physics.engineTorque = 610.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5600.0f; d.physics.shiftDownRpm = 2500.0f;
        d.physics.finalDrive = 3.5f; d.physics.gearRatios = {2.52f, 1.52f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.5f; d.physics.centerOfMassForward = -0.02f; d.physics.frontSpringHz = 1.35f; d.physics.rearSpringHz = 1.35f; d.physics.brakeTorque = 1900.0f;
        d.physics.dragCoefficient = 0.6f; d.physics.frontalArea = 1.85f; d.physics.frontGrip = 0.84f; d.physics.rearGrip = 0.98f; d.physics.suspensionTravel = 0.1863f;
        list.push_back(std::move(d));
    }
    { // Kazehara Kitsune D-Spec
        CarDesign d;
        d.make = "Kazehara"; d.model = "Kitsune D-Spec"; d.slug = "kazehara-kitsune-d-spec"; d.year = 1998; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1250.0f; d.physics.engineTorque = 420.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7800.0f; d.physics.shiftUpRpm = 7400.0f; d.physics.shiftDownRpm = 3700.0f;
        d.physics.finalDrive = 3.69f; d.physics.gearRatios = {3.63f, 2.38f, 1.76f, 1.32f, 1.0f, 0.77f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.45f; d.physics.centerOfMassForward = 0.06f; d.physics.frontSpringHz = 1.95f; d.physics.rearSpringHz = 1.95f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 1.95f; d.physics.frontGrip = 1.06f; d.physics.rearGrip = 1.04f; d.physics.suspensionTravel = 0.1153f;
        list.push_back(std::move(d));
    }
    { // Minato Pixel 660
        CarDesign d;
        d.make = "Minato"; d.model = "Pixel 660"; d.slug = "minato-pixel-660"; d.year = 1995; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 720.0f; d.physics.engineTorque = 118.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 9000.0f; d.physics.shiftUpRpm = 8500.0f; d.physics.shiftDownRpm = 4800.0f;
        d.physics.finalDrive = 5.0f; d.physics.gearRatios = {3.75f, 2.18f, 1.52f, 1.12f, 0.89f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 3;
        d.physics.centerOfMassHeight = 0.42f; d.physics.centerOfMassForward = -0.12f; d.physics.frontSpringHz = 1.8f; d.physics.rearSpringHz = 1.85f; d.physics.brakeTorque = 1500.0f;
        d.physics.dragCoefficient = 0.38f; d.physics.frontalArea = 1.5f; d.physics.frontGrip = 0.96f; d.physics.rearGrip = 1.0f; d.physics.suspensionTravel = 0.1226f;
        list.push_back(std::move(d));
    }
    { // Minato Zephyr R
        CarDesign d;
        d.make = "Minato"; d.model = "Zephyr R"; d.slug = "minato-zephyr-r"; d.year = 2015; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1060.0f; d.physics.engineTorque = 205.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7500.0f; d.physics.shiftUpRpm = 7000.0f; d.physics.shiftDownRpm = 3500.0f;
        d.physics.finalDrive = 2.87f; d.physics.gearRatios = {5.09f, 2.99f, 2.04f, 1.59f, 1.29f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::Inline4; d.cylinders = 4;
        d.physics.centerOfMassHeight = 0.43f; d.physics.centerOfMassForward = 0.02f; d.physics.frontSpringHz = 1.7f; d.physics.rearSpringHz = 1.7f; d.physics.brakeTorque = 2200.0f;
        d.physics.dragCoefficient = 0.38f; d.physics.frontalArea = 1.8f; d.physics.frontGrip = 1.0f; d.physics.rearGrip = 1.02f; d.physics.suspensionTravel = 0.136f;
        list.push_back(std::move(d));
    }
    { // Valdoro Cuneo 512
        CarDesign d;
        d.make = "Valdoro"; d.model = "Cuneo 512"; d.slug = "valdoro-cuneo-512"; d.year = 1985; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1490.0f; d.physics.engineTorque = 500.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7500.0f; d.physics.shiftUpRpm = 7000.0f; d.physics.shiftDownRpm = 3600.0f;
        d.physics.finalDrive = 4.09f; d.physics.gearRatios = {2.26f, 1.52f, 1.13f, 0.86f, 0.71f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.42f; d.physics.centerOfMassForward = -0.16f; d.physics.frontSpringHz = 1.8f; d.physics.rearSpringHz = 1.9f; d.physics.brakeTorque = 2900.0f;
        d.physics.dragCoefficient = 0.42f; d.physics.frontalArea = 1.9f; d.physics.frontGrip = 1.02f; d.physics.rearGrip = 1.12f; d.physics.suspensionTravel = 0.1188f;
        list.push_back(std::move(d));
    }
    { // Regent Sovereign
        CarDesign d;
        d.make = "Regent"; d.model = "Sovereign"; d.slug = "regent-sovereign-2018"; d.year = 2018; d.oneOff = d.custom = true;
        d.style = BodyStyle::Sedan; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2560.0f; d.physics.engineTorque = 900.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6000.0f; d.physics.shiftUpRpm = 5500.0f; d.physics.shiftDownRpm = 2000.0f;
        d.physics.finalDrive = 2.81f; d.physics.gearRatios = {4.71f, 3.14f, 2.1f, 1.67f, 1.29f, 1.0f, 0.84f, 0.67f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 12;
        d.physics.centerOfMassHeight = 0.62f; d.physics.centerOfMassForward = 0.08f; d.physics.frontSpringHz = 1.1f; d.physics.rearSpringHz = 1.15f; d.physics.brakeTorque = 3500.0f;
        d.physics.dragCoefficient = 0.36f; d.physics.frontalArea = 2.85f; d.physics.frontGrip = 0.92f; d.physics.rearGrip = 0.94f; d.physics.suspensionTravel = 0.2379f;
        list.push_back(std::move(d));
    }
    { // Nordlund Boreal RS Estate
        CarDesign d;
        d.make = "Nordlund"; d.model = "Boreal RS Estate"; d.slug = "nordlund-boreal-rs-estate"; d.year = 2020; d.oneOff = d.custom = true;
        d.style = BodyStyle::Hatchback; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 2075.0f; d.physics.engineTorque = 800.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6600.0f; d.physics.shiftUpRpm = 6200.0f; d.physics.shiftDownRpm = 2600.0f;
        d.physics.finalDrive = 3.2f; d.physics.gearRatios = {5.0f, 3.2f, 2.14f, 1.72f, 1.31f, 1.0f, 0.82f, 0.64f}; d.physics.drive = DriveLayout::AllWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.53f; d.physics.centerOfMassForward = 0.12f; d.physics.frontSpringHz = 1.65f; d.physics.rearSpringHz = 1.7f; d.physics.brakeTorque = 3700.0f;
        d.physics.dragCoefficient = 0.35f; d.physics.frontalArea = 2.45f; d.physics.frontGrip = 1.06f; d.physics.rearGrip = 1.08f; d.physics.suspensionTravel = 0.136f;
        list.push_back(std::move(d));
    }
    { // Harlan Nomad Boogie
        CarDesign d;
        d.make = "Harlan"; d.model = "Nomad Boogie"; d.slug = "harlan-nomad-boogie"; d.year = 1976; d.oneOff = d.custom = true;
        d.style = BodyStyle::SUV; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1850.0f; d.physics.engineTorque = 434.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 4800.0f; d.physics.shiftUpRpm = 4400.0f; d.physics.shiftDownRpm = 1700.0f;
        d.physics.finalDrive = 3.55f; d.physics.gearRatios = {2.45f, 1.45f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.78f; d.physics.centerOfMassForward = 0.14f; d.physics.frontSpringHz = 1.25f; d.physics.rearSpringHz = 1.3f; d.physics.brakeTorque = 2300.0f;
        d.physics.dragCoefficient = 0.52f; d.physics.frontalArea = 3.05f; d.physics.frontGrip = 0.82f; d.physics.rearGrip = 0.86f; d.physics.suspensionTravel = 0.197f;
        list.push_back(std::move(d));
    }
    { // Ashcombe Apex GT3-R
        CarDesign d;
        d.make = "Ashcombe"; d.model = "Apex GT3-R"; d.slug = "ashcombe-apex-gt3-r"; d.year = 2016; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1300.0f; d.physics.engineTorque = 635.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 7600.0f; d.physics.shiftUpRpm = 7200.0f; d.physics.shiftDownRpm = 4200.0f;
        d.physics.finalDrive = 3.6f; d.physics.gearRatios = {2.9f, 2.1f, 1.65f, 1.34f, 1.12f, 0.95f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.38f; d.physics.centerOfMassForward = 0.0f; d.physics.frontSpringHz = 2.6f; d.physics.rearSpringHz = 2.7f; d.physics.brakeTorque = 3900.0f;
        d.physics.dragCoefficient = 0.45f; d.physics.frontalArea = 2.05f; d.physics.frontGrip = 1.28f; d.physics.rearGrip = 1.32f; d.physics.suspensionTravel = 0.0841f;
        list.push_back(std::move(d));
    }
    { // Redfield Stormhawk 66
        CarDesign d;
        d.make = "Redfield"; d.model = "Stormhawk 66"; d.slug = "redfield-stormhawk-66"; d.year = 1966; d.oneOff = d.custom = true;
        d.style = BodyStyle::Coupe; d.bed = false;
        d.paints = {glm::vec3(0.5f)}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = 1200.0f; d.physics.engineTorque = 570.0f; d.physics.idleRpm = 800.0f; d.physics.redlineRpm = 6600.0f; d.physics.shiftUpRpm = 6200.0f; d.physics.shiftDownRpm = 3000.0f;
        d.physics.finalDrive = 2.77f; d.physics.gearRatios = {2.22f, 1.43f, 1.19f, 1.0f}; d.physics.drive = DriveLayout::RearWheel; d.sound = EngineSound::V8; d.cylinders = 8;
        d.physics.centerOfMassHeight = 0.38f; d.physics.centerOfMassForward = -0.14f; d.physics.frontSpringHz = 1.9f; d.physics.rearSpringHz = 2.0f; d.physics.brakeTorque = 2700.0f;
        d.physics.dragCoefficient = 0.35f; d.physics.frontalArea = 1.7f; d.physics.frontGrip = 0.97f; d.physics.rearGrip = 1.03f; d.physics.suspensionTravel = 0.1121f;
        list.push_back(std::move(d));
    }
