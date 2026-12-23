/*
 * Tutorial, Mission 1: running a city (docs/tutorial/mission1_city_DRAFT.md).
 *
 * Started from the title's "Tutorial": a fresh game that is never saved, so the player's own save
 * is untouched. Each lesson shows once, the first time its screen is reached. The goal, on the
 * bottom bar: conscript recruits in Aladda, make a unit from them, then camp that army.
 */
#include "fe_internal.h"
#include <string.h>

static const char *const lesson_title[TUT_LESSONS] = {
    "THE WORLD MAP", "CITY STATUS", "DEVELOP", "CONSCRIPT", "TAX", "YOUR ARMY", "END MONTH", "CAMP"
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
};

static const char *const goal_text[] = {
    "Goal: in Aladda, Conscript some recruits (OK on Aladda, then City).",
    "Goal: Make a unit from the recruits (OK on your army, then Army).",
    "Goal: Camp your army (OK on your army, then Camp).",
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
    if (!a->tutorial || a->tut_step < 0 || a->tut_step > 2) return NULL;
    return goal_text[a->tut_step];
}

void tut_event(app *a, int ev)
{
    if (!a->tutorial) return;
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
