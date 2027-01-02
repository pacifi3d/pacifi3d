/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/*
 * settings.c
 *
 * Choices remembered between games.
 */

#include "settings.h"

#include <SDL3/SDL.h>
#include <stdio.h>

#include "render.h"
#include "video.h"

const char *const style_names[MAX_STYLES] = {
    [STYLE_FLAT] = "flat",   [STYLE_SHADED] = "shaded", [STYLE_SHINY] = "shiny",
    [STYLE_NIGHT] = "night", [STYLE_NEON] = "neon",
};
const char *const view_names[MAX_VIEWS] = {
    [CLASSIC] = "classic",
    [THIRD_PERSON] = "third",
    [FIRST_PERSON] = "first",
    [CHASE_VIEW] = "chase",
};
static const char *const switch_names[2] = {"off", "on"};
static const char *const side_names[2] = {"left", "right"};
static const char *const coins_names[MAX_COINS] = {
    [COINS_FREE] = "free",
    [COINS_1] = "1",
    [COINS_HALF] = "half",
    [COINS_2] = "2",
};
static const char *const lives_names[MAX_LIVES] = {
    [LIVES_1] = "1",
    [LIVES_2] = "2",
    [LIVES_3] = "3",
    [LIVES_5] = "5",
};
static const char *const bonus_names[MAX_BONUS] = {
    [BONUS_10000] = "10000",
    [BONUS_15000] = "15000",
    [BONUS_20000] = "20000",
    [BONUS_NONE] = "none",
};
static const char *const difficulty_names[MAX_DIFFICULTY] = {
    [HARD] = "hard",
    [NORMAL] = "normal",
};

static char saved[256]; /* what the file holds */

/* where the file is, with something added to its name */
static bool settings_path(char *path, size_t size, const char *extra) {
    char *folder = SDL_GetPrefPath(NULL, "Pacifi3D");
    int length;

    if (folder == NULL) return false;
    length = SDL_snprintf(path, size, "%ssettings.txt%s", folder, extra);
    SDL_free(folder);
    return length > 0 && (size_t)length < size;
}

static void settings_write(const settings *s, char *text, size_t size) {
    SDL_snprintf(text, size,
                 "style=%s\nview=%s\nfullscreen=%s\ntilt=%.2f\nturn=%.2f\njoystick=%s\n"
                 "coins=%s\nlives=%s\nbonus=%s\ndifficulty=%s\n",
                 style_names[s->style], view_names[s->view], switch_names[s->fullscreen], s->tilt,
                 s->turn, side_names[s->joystick_right], coins_names[s->arcade.coins],
                 lives_names[s->arcade.lives], bonus_names[s->arcade.bonus],
                 difficulty_names[s->arcade.difficulty]);
}

/* the position of a name in a list, or otherwise if it isn't there */
static int find_name(const char *name, const char *const *names, int count, int otherwise) {
    int i;

    for (i = 0; i < count; i++) {
        if (!SDL_strcasecmp(name, names[i])) return i;
    }
    return otherwise;
}

static double find_number(const char *text, double lowest, double highest, double otherwise) {
    char *end;
    double number = SDL_strtod(text, &end);

    /* written so that "not a number" is turned down too */
    if (end == text || *end != '\0' || !(number >= lowest && number <= highest)) return otherwise;
    return number;
}

void settings_load(settings *s) {
    char path[1024];
    char *text, *line, *value, *rest = NULL;

    /* without a file there is nothing to save until something changes */
    settings_write(s, saved, sizeof(saved));

    if (!settings_path(path, sizeof(path), "")) return;
    text = SDL_LoadFile(path, NULL);
    if (text == NULL) return;

    for (line = SDL_strtok_r(text, "\r\n", &rest); line != NULL;
         line = SDL_strtok_r(NULL, "\r\n", &rest)) {
        value = SDL_strchr(line, '=');
        if (value == NULL) continue;
        *value++ = '\0';

        if (!SDL_strcasecmp(line, "style")) {
            s->style = find_name(value, style_names, MAX_STYLES, s->style);
        } else if (!SDL_strcasecmp(line, "view")) {
            s->view = find_name(value, view_names, MAX_VIEWS, s->view);
        } else if (!SDL_strcasecmp(line, "fullscreen")) {
            s->fullscreen = find_name(value, switch_names, 2, s->fullscreen);
        } else if (!SDL_strcasecmp(line, "tilt")) {
            s->tilt = find_number(value, MINTILT, MAXTILT, s->tilt);
        } else if (!SDL_strcasecmp(line, "turn")) {
            s->turn = find_number(value, MINTURN, MAXTURN, s->turn);
        } else if (!SDL_strcasecmp(line, "joystick")) {
            s->joystick_right = find_name(value, side_names, 2, s->joystick_right);
        } else if (!SDL_strcasecmp(line, "coins")) {
            s->arcade.coins = find_name(value, coins_names, MAX_COINS, s->arcade.coins);
        } else if (!SDL_strcasecmp(line, "lives")) {
            s->arcade.lives = find_name(value, lives_names, MAX_LIVES, s->arcade.lives);
        } else if (!SDL_strcasecmp(line, "bonus")) {
            s->arcade.bonus = find_name(value, bonus_names, MAX_BONUS, s->arcade.bonus);
        } else if (!SDL_strcasecmp(line, "difficulty")) {
            s->arcade.difficulty =
                find_name(value, difficulty_names, MAX_DIFFICULTY, s->arcade.difficulty);
        }
    }
    SDL_free(text);
    settings_write(s, saved, sizeof(saved));
}

void settings_save(const settings *s) {
    char path[1024], new_path[1024];
    char text[sizeof(saved)];

    settings_write(s, text, sizeof(text));
    if (!SDL_strcmp(text, saved)) return;

    /* don't try again until something else changes */
    SDL_strlcpy(saved, text, sizeof(saved));

    /* write a new file first, so the old one is safe if that goes wrong */
    if (!settings_path(path, sizeof(path), "") ||
        !settings_path(new_path, sizeof(new_path), ".new") ||
        !SDL_SaveFile(new_path, text, SDL_strlen(text)) || !SDL_RenamePath(new_path, path)) {
        fprintf(stderr, "Could not save settings: %s\n", SDL_GetError());
    }
}
