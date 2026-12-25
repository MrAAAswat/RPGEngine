// Lights and particles (phase 41): the light map's maths, which the game's GL pass and the map
// preview share, and the particles' determinism. (ColorGradeTest.LightingParse has display.json's
// lighting; MapCatalogTest.LightFieldErrorsNameField props.json's light.)
#include "GameConfig.hpp"
#include "Lighting.hpp"
#include "ParticleSystem.hpp"
#include "TestHelpers.hpp"

using json = nlohmann::json;

TEST(LightingTest, LightMapAtAPixelIsAmbientPlusFalloffAtMostOne) {
    EXPECT_FLOAT_EQ(LightMaths::Falloff(0, 10), 1.0f);
    EXPECT_FLOAT_EQ(LightMaths::Falloff(25, 10), 0.75f * 0.75f);   // half way: (1 - 1/4)^2
    EXPECT_FLOAT_EQ(LightMaths::Falloff(100, 10), 0.0f);
    EXPECT_FLOAT_EQ(LightMaths::Falloff(400, 10), 0.0f);

    Ambient ambient;
    ambient.level = 0.5f;
    ambient.color[2] = 0.5f;   // a little yellow where nothing shines
    std::vector<std::string> errors;
    const LightSource source = LightSource::Parse(json::parse(R"({"radius": 2, "color": [1, 0.5, 0], "at": [1, 1]})"),
                                                  "props.json: prop 1: light", errors);
    ASSERT_TRUE(errors.empty());
    // "at" is in cells from the picture's middle, y down; world units have y up.
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE;
    const LitPoint lamp = LightMaths::Place(source, {100, 100}, 0, 7);
    EXPECT_FLOAT_EQ(lamp.x, 100 + cell);
    EXPECT_FLOAT_EQ(lamp.y, 100 - cell);
    EXPECT_FLOAT_EQ(lamp.radius, 2 * cell);

    float out[3];
    LightMaths::At(ambient, {lamp}, lamp.x, lamp.y, out);   // in the middle: 0.5 + 1, at most 1
    EXPECT_FLOAT_EQ(out[0], 1.0f);
    EXPECT_FLOAT_EQ(out[1], 1.0f);
    EXPECT_FLOAT_EQ(out[2], 0.25f);
    LightMaths::At(ambient, {lamp}, lamp.x + cell, lamp.y, out);   // half way out
    EXPECT_FLOAT_EQ(out[1], 0.5f + 0.5f * 0.5625f);
    LightMaths::At(ambient, {lamp, lamp}, lamp.x + 3 * cell, lamp.y, out);   // out of reach
    EXPECT_FLOAT_EQ(out[0], 0.5f);

    // Multiplied in as the GL pass does: the light map in 8 bits, then the product rounded.
    EXPECT_EQ(LightMaths::Multiply(255, 1.0f), 255);
    EXPECT_EQ(LightMaths::Multiply(200, 0.5f), 100);   // 0.5 is stored as 128/255
    EXPECT_EQ(LightMaths::Multiply(200, 0.0f), 0);

    // Flicker dims by at most its amount and is the same for the same moment and seed.
    for (float t = 0; t < 2000; t += 37) {
        const float k = LightMaths::Flicker(0.3f, t, 5);
        EXPECT_GE(k, 0.7f - 1e-6f);
        EXPECT_LE(k, 1.0f);
        EXPECT_EQ(k, LightMaths::Flicker(0.3f, t, 5));
    }
    EXPECT_FLOAT_EQ(LightMaths::Flicker(0, 500, 5), 1.0f);
    EXPECT_NE(LightMaths::Flicker(0.3f, 500, 5), LightMaths::Flicker(0.3f, 500, 6));
}

TEST(ParticleSystemTest, SameSeedSamePositions) {
    std::vector<std::string> errors;
    const ParticleSettings smoke = ParticleSettings::Parse(json::parse(R"({"kind": "smoke", "rate": 20})"), "p", errors);
    const ParticleSettings dust = ParticleSettings::Parse(json::parse(R"({"kind": "dust", "area": 2})"), "p", errors);
    ASSERT_TRUE(errors.empty());
    auto run = [&](uint32_t seed) {
        ParticleSystem system;
        system.Seed(seed);
        system.AddEmitter(smoke, {0, 0});
        system.AddEmitter(dust, {200, 50});
        for (int i = 0; i < 300; ++i) system.Step(1000.0f / 60.0f);   // five seconds of 60 Hz steps
        return system.Particles();
    };
    const auto a = run(9), b = run(9), c = run(10);
    ASSERT_EQ(a.size(), b.size());
    ASSERT_FALSE(a.empty());
    bool differs = a.size() != c.size();
    for (size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].at, b[i].at);
        EXPECT_EQ(a[i].age, b[i].age);
        if (i < c.size() && a[i].at != c[i].at) differs = true;
    }
    EXPECT_TRUE(differs) << "another seed gives other particles";

    // Smoke rises and grows; nobody lives past their life; an emitter keeps at most its cap.
    ParticleSettings thick = smoke;
    thick.rate = 60;
    ParticleSystem system;
    system.AddEmitter(thick, {0, 0});
    for (int i = 0; i < 600; ++i) system.Step(1000.0f / 60.0f);
    EXPECT_LE(system.Particles().size(), ParticleSystem::MAX_PER_EMITTER);
    for (const Particle& p : system.Particles()) {
        EXPECT_LT(p.age, p.life);
        EXPECT_GT(p.velocity.y, 0.0f);
        EXPECT_GE(p.Size(), p.size);
        EXPECT_LE(p.Alpha(), p.alpha);
    }
}

TEST(ParticleSystemTest, SettingsErrorsNameTheField) {
    std::vector<std::string> errors;
    const ParticleSettings s = ParticleSettings::Parse(json::parse(R"({"kind": "fog", "rate": 0, "size": 3})"),
                                                       "props.json: prop 9: particles", errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "props.json: prop 9: particles: unknown field \"size\" (kind, rate, area, color)",
                          "props.json: prop 9: particles.kind: expected \"smoke\" or \"dust\", got \"fog\"",
                          "props.json: prop 9: particles.rate: expected a number from 0.1 to 60.0, got 0",
                      }));
    EXPECT_EQ(s.kind, ParticleSettings::Kind::DUST);
    EXPECT_FLOAT_EQ(s.rate, ParticleSettings{}.rate);
}
