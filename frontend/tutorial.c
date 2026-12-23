/*
 * Tutorial missions, started from the title's "Tutorial". Each is a fresh game that is never saved,
 * so the player's own save is untouched. Each lesson shows once, the first time its screen is
 * reached; the goal is on the bottom bar.
 *
 * Mission 1, running a city (docs/tutorial/mission1_city_DRAFT.md): conscript recruits in Aladda,
 *   make a unit from them, then camp that army.
 * Mission 2, a field battle: the standard army against a small goblin band on HILLBRSH. Move a unit,
 *   fire missiles, attack hand to hand, end the turn, then win (a Marginal Victory or better).
 */
#include "fe_internal.h"
#include <stdio.h>
#include <string.h>

static const char *const lesson_title[TUT_LESSONS] = {
    "THE WORLD MAP", "CITY STATUS", "DEVELOP", "CONSCRIPT", "TAX", "YOUR ARMY", "END MONTH", "CAMP",
    "THE BATTLE MAP", "PLACING YOUR UNITS", "ORDERS", "FIRE", "ATTACK", "THE BATTLE MENU", "THE ENEMY'S TURN"
};

/* the lesson text, one paragraph per entry ("" is a blank line); the message box wraps them */
static const char *const lesson_text[TUT_LESSONS][10] = {
    [TUT_MAP] = {
        "This is Aragon. The box is your cursor: steer it with the d-pad. Press OK on a square to see "
        "what you can do there, or MENU for the game menu. Your home, Aladda, is under the cursor now.",
        "",
        "Your goal is on the bottom bar.", NULL },
    [TUT_CITY] = {
        "Everything about a city on one page. Most lines show two numbers: where it stands, and how it "
        "moved since last month.",
        "",
        "Population, Morale, Loyalty, Health: how many people live here and how they feel. Unhappy, "
        "disloyal or sick cities produce less.",
        "Tax is your cut. Store is goods held in reserve. Trade is gold moving in and out.",
        "Recruits are people ready to be turned into soldiers. Income is what the city brought in last month.",
        "Movement and Attrition are this month's weather. In the cold months, armies outside a friendly "
        "city lose men every square they march.", NULL },
    [TUT_DEVELOP] = {
        "Spend gold to grow the city's five trades: farming, lumber, mining, manufacturing and commerce. "
        "How far each can grow depends on the land and the people. Growth raises income and keeps people "
        "content. You can only spend gold you have.", NULL },
    [TUT_CONSCRIPT] = {
        "Turn townsfolk into recruits right now. It costs you: fewer people, lower morale, lower loyalty, "
        "and the more you take at once, the worse it gets.",
        "",
        "Recruits wait in the city until you make them into a unit.", NULL },
    [TUT_TAX] = {
        "Pick next month's rate, from 0 to 80 percent. Heavy taxes fill the treasury but sour the city; "
        "light taxes win it over.", NULL },
    [TUT_ARMY] = {
        "Make: build a new unit from the city's recruits, then choose its gear. Every unit costs gold each "
        "month; mounted units cost more.",
        "Hire: take on a hero. Better heroes cost more.",
        "Equip: change a unit's gear. Some items exclude others.",
        "Reinf: top up a unit with recruits. Too many green recruits water down a veteran unit.",
        "Train: pay for experience. A training unit sits out the rest of the month.",
        "Decom: break up a unit; its men go back to the recruits.", NULL },
    [TUT_END] = {
        "Ending the month brings in taxes, refreshes your armies' movement and finishes any training. Your "
        "cities then grow or shrink depending on how well you have treated them, and on luck.", NULL },
    [TUT_CAMP] = {
        "When the weather turns, an army can make camp. Camped armies lose no men to the cold, but they are "
        "slow to get moving again afterwards. An army needs about half its movement left to camp.", NULL },
    [TUT_BATTLE] = {
        "A goblin band blocks the road. This is the battle map: your army against theirs, square by square. "
        "Steer the cursor with the d-pad. OK on one of your units gives it orders; OK on an empty square, "
        "or MENU, opens the battle menu.",
        "",
        "How a battle is won: by the losses each side takes, by holding the ground around the centre of the "
        "map, and by time. The victory points (VP) on the top bar keep the score.", NULL },
    [TUT_PLACE] = {
        "First your units take the field, one at a time, inside your starting box. Move the cursor and press "
        "OK to put the named unit there, or press BACK for random placement.", NULL },
    [TUT_ORDERS] = {
        "Move: walk the unit to the square you pick. Force March: go half again as far, at a cost to "
        "stamina and morale.",
        "Attack: strike an enemy in the next square. Fire: shoot at a square in range (bows and thrown "
        "weapons only).",
        "Cast Spell: for rangers, priests and mages. Entrench: dig in where you stand, which protects "
        "against both kinds of attack; it needs about half the unit's moves. Supply: buy fresh missiles "
        "from the war chest.", NULL },
    [TUT_FIRE] = {
        "Pick a square to shoot at. Missiles hit everyone in that square, and nearer targets are easier. "
        "Too far away and you cannot shoot at all.", NULL },
    [TUT_ATTACK] = {
        "Pick an enemy square next to your units. Hand is an ordinary attack; a Charge or an Overrun hits "
        "harder but needs more moves left. Choose None to step back out.", NULL },
    [TUT_BMENU] = {
        "End Turn: let everyone else move. Next Unit: jump to a unit that still has moves. Auto Move: "
        "hand the rest of this turn to your commanders. Status and Battle Log: how it stands. Quit Battle: "
        "leave the field, but only after the first few turns, or it counts as a retreat.", NULL },
    [TUT_ENDTURN] = {
        "Ending your turn refills your units' moves, and the other sides take theirs. A battle lasts at "
        "most 24 turns; after that the men are too tired to go on.", NULL },
};

static const char *const goal_text[] = {
    "Goal: in Aladda, Conscript some recruits (OK on Aladda, then City).",
    "Goal: Make a unit from the recruits (OK on your army, then Army).",
    "Goal: Camp your army (OK on your army, then Camp).",
};
static const char *const goal2_text[] = {
    "Goal: Move a unit (OK on it, then Move).",
    "Goal: Fire missiles at the goblins (bowmen or javelins: OK, then Fire).",
    "Goal: Attack a goblin square hand to hand (OK on a unit next to it, then Attack).",
    "Goal: End your turn (MENU, then End Turn).",
    "Goal: Win the battle.",
};

void tut_lesson(app *a, int id)
{
    if (!a->tutorial || id < 0 || id >= TUT_LESSONS || (a->tut_seen >> id & 1)) return;
    a->tut_seen |= 1u << id;
    a->nmsg = 0;
    for (int i = 0; lesson_text[id][i]; i++) fe_queue_line(a, lesson_text[id][i]);
    fe_show_queue(a, lesson_title[id]);
}

const char *tut_goal(const app *a)
{
    if (!a->tutorial || a->tut_step < 0) return NULL;
    if (a->tutorial == 2) return a->tut_step <= 4 ? goal2_text[a->tut_step] : NULL;
    return a->tut_step <= 2 ? goal_text[a->tut_step] : NULL;
}

void tut_event(app *a, int ev)
{
    if (!a->tutorial) return;
    if (a->tutorial == 2) {                              /* the battle's steps, in order; winning is checked after */
        static const int need[4] = { TUT_EV_BMOVE, TUT_EV_FIRE, TUT_EV_MELEE, TUT_EV_ENDTURN };
        if (a->tut_step < 4 && ev == need[a->tut_step]) a->tut_step++;
        return;
    }
    if (a->tut_step == 0 && ev == TUT_EV_CONSCRIPT) a->tut_step = 1;
    else if (a->tut_step == 1 && ev == TUT_EV_MAKE) a->tut_step = 2;
    else if (a->tut_step == 2 && ev == TUT_EV_CAMP) {
        a->tut_step = 3;
        fe_message(a, "MISSION COMPLETE",
                   "You drafted new soldiers, formed them into a unit and made camp.\n\n"
                   "That is the heart of running a city: people become recruits, recruits become units, "
                   "and armies look after themselves through the seasons.\n\nBack to the title.");
        a->tut_done = 1;
    }
}

/* Mission 2: the standard army (a fresh game) against a small goblin band on HILLBRSH, as the game's
   own encounters build them: level-0 templates (Spear-0 130, Jav-0 125) under an army name. */
int tut_mission2(app *a)
{
    soa_state *s = a->s;
    soa_battle_reset(s, 24, 7);                          /* clear day: sight 9 squares (1 + 24 / 3) */
    snprintf(s->bset.name[0], sizeof s->bset.name[0], "Goblins");
    snprintf(s->bset.map, sizeof s->bset.map, "HILLBRSH");
    soa_battle_add(s, 0, 3, 130, 0, 10, 10);            /* three spear bands, a few squares off (box 10-14) */
    soa_battle_add(s, 0, 2, 125, 0, 10, 10);            /* two javelin bands */
    soa_battle_add_party(s, 3, 10, 0);
    soa_battle_result res;
    memset(&res, 0, sizeof res);
    int fought = fe_battle(a, s, a->d, &res);
    a->in_game = 0;                                      /* the result shows over the title, not the world map */
    if (!fought) return 0;
    a->nmsg = 0;
    if (res.score >= 0 && a->tut_step >= 4) {
        fe_message(a, "MISSION COMPLETE",
                   "The goblins are beaten: %s.\n\n"
                   "Moving, shooting, closing in and ending your turn are all a battle asks of you. "
                   "The rest is judgement: when to shoot and when to charge, and which ground to hold.\n\n"
                   "Back to the title.", soa_victory_name(res.score));
        return 1;
    }
    if (res.score >= 0)
        fe_message(a, "A WIN, BUT...", "%s, but not every step was done: the bottom bar showed what was "
                   "left. Try the mission again from the title.", soa_victory_name(res.score));
    else
        fe_message(a, "DEFEAT", "%s. The goblins held the field. Try again from the title: shoot first, "
                   "and close in together.", soa_victory_name(res.score));
    return 0;
}
