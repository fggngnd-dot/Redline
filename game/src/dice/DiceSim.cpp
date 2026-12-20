// The dice games' place in the simulation: what Teo's keys and body do while
// he's in one, and stepping the games themselves. (Members of Simulation,
// kept here with the rest of the dice code.)

#include "Simulation.h"
#include "dice/DiceSystem.h"

namespace sandbox {

dice::DiceContext Simulation::diceContext()
{
    return {*m_world, *m_peds, *m_fight, *m_services, *m_traffic, *m_physics, pedestriansEnabled};
}

// Before the player moves: in a game, the keys are for the game.
void Simulation::readDice(SimInput& input)
{
    m_diceIn = {};
    m_diceIn.act = input.diceAct;
    m_diceIn.cash = input.cash;
    Player& me = *m_player;
    if (m_dice->playerIn()) {
        m_diceIn.leave = input.enterExit;
        m_diceIn.fireHeld = input.combat.fire;
        m_diceIn.stick = input.move;
        // Where the dice system wants him, as a push of the stick (with the
        // camera at yaw 0, forward is -Z and right is +X).
        const glm::vec2 walk = m_dice->playerWalk(), move{walk.x, -walk.y};
        const combat::CombatInput look = input.combat;
        SimInput quiet;
        quiet.cameraYaw = 0.0f;
        quiet.move = move;
        quiet.walk = true;
        quiet.cash = input.cash;
        quiet.combat.cameraPos = look.cameraPos;
        quiet.combat.cameraDir = look.cameraDir;
        if (m_combat->current() != combat::WeaponId::Fists)
            quiet.combat.select = int(combat::WeaponId::Fists); // hands empty
        input = quiet;
    }
    me.diceStance = m_dice->playerStance();
    me.diceYaw = m_dice->playerIn() ? m_dice->playerYaw() : me.yaw();
}

void Simulation::stepDice()
{
    m_dice->enabled = diceEnabled;
    dice::DiceInput& in = m_diceIn;
    in.feet = m_playerCar ? m_playerCar->current.position : m_player->feet();
    in.yaw = m_player->yaw();
    in.onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    in.down = m_player->state() == Player::State::Ragdoll || m_wastedTimer > 0.0f || m_bustedTimer > 0.0f;
    in.health = m_health;
    in.stars = m_services->wanted().stars();
    in.hour = m_hourOfDay;
    in.rain = m_weather->rainRateAt(in.feet);
    dice::DiceContext ctx = diceContext();
    m_dice->step(in, ctx, kStep, m_time);
}

uint32_t Simulation::startDiceGame(float reach, int wantStoop)
{
    dice::DiceContext ctx = diceContext();
    return m_dice->startNear(ctx, m_player->feet(), reach, wantStoop);
}

bool Simulation::scatterDiceGame()
{
    return m_dice->scatter();
}

} // namespace sandbox
