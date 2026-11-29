#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"

#include "esp_timer.h"

#define PLAYER_INTERVAL_MS 50
#define PLAYER_PAUSE_INTERVAL_MS 2000

#define LED_PIN 8
#define BLINK_PERIOD_MS 1000

#define REST 0
#define NOTE_C4 262
#define NOTE_D4 294
#define NOTE_E4 330
#define NOTE_F4 349
#define NOTE_G4 392
#define NOTE_A4 440
#define NOTE_B4 494
#define NOTE_C5 523
#define NOTE_D5 587
#define NOTE_E5 659
#define NOTE_G5 784

typedef struct Note Note;
typedef struct Melody Melody;

struct Note {
    uint16_t freq;
    uint8_t div;
};

struct Melody
{
    const Note *notes;
    size_t len;
    uint8_t bpm;
};

typedef struct {
    bool isPlaying;
    const Melody *melody;
    size_t currentNoteIndex;
    uint8_t tickCount;
    uint8_t noteTicks;
    size_t songIndex;
} Player;

static const Note snd_startup[] = {
    {NOTE_C5, 16}, {NOTE_E5, 16}, {NOTE_G5, 8},
};
static const Note baby_shark[] = {
    {NOTE_C5, 16}, {NOTE_D5, 16}, {NOTE_E5, 16}, {REST, 8},
    {NOTE_C5, 16}, {NOTE_D5, 16}, {NOTE_E5, 16}, {REST, 8},
    {NOTE_C5, 16}, {NOTE_D5, 16}, {NOTE_E5, 16},
};
static const Note jingle_bells[] = {
    {NOTE_E5, 4}, {NOTE_E5, 4}, {NOTE_E5, 2},
    {NOTE_E5, 4}, {NOTE_E5, 4}, {NOTE_E5, 2},
    {NOTE_E5, 4}, {NOTE_G5, 4}, {NOTE_C5, 4}, {NOTE_D5, 4},
    {NOTE_E5, 1},
};
static const Note rock_you[] = {
    {NOTE_C4, 8}, {NOTE_C4, 8}, {NOTE_D4, 8}, {REST, 8},
    {NOTE_C4, 8}, {NOTE_C4, 8}, {NOTE_D4, 8}, {REST, 8},
    {NOTE_C4, 8}, {NOTE_C4, 8}, {NOTE_D4, 8}, {REST, 8},
    {NOTE_E4, 4}, {REST, 4},
};
static const Note twinkle[] = {
    {NOTE_C4, 4}, {NOTE_C4, 4}, {NOTE_G4, 4}, {NOTE_G4, 4},
    {NOTE_A4, 4}, {NOTE_A4, 4}, {NOTE_G4, 2},
    {NOTE_F4, 4}, {NOTE_F4, 4}, {NOTE_E4, 4}, {NOTE_E4, 4},
    {NOTE_D4, 4}, {NOTE_D4, 4}, {NOTE_C4, 2},
};

static const Melody startUpMelody = {
    .len = sizeof(snd_startup) / sizeof(snd_startup[0]),
    .notes = snd_startup,
    .bpm = 150
};
static const Melody jingleBellsMelody = {
    .len = sizeof(jingle_bells) / sizeof(jingle_bells[0]),
    .notes = jingle_bells,
    .bpm = 150
};
static const Melody twinkleMelody = {
    .len = sizeof(twinkle) / sizeof(twinkle[0]),
    .notes = twinkle,
    .bpm = 100
};
static const Melody babySharkMelody = {
    .len = sizeof(baby_shark) / sizeof(baby_shark[0]),
    .notes = baby_shark,
    .bpm = 100
};
static const Melody rockYouMelody = {
    .len = sizeof(rock_you) / sizeof(rock_you[0]),
    .notes = rock_you,
    .bpm = 75
};
typedef enum { JINGLE, TWINKLE, SHARK, ROCKYOU, MELODY_COUNT } playlistId;

const Melody *playlist[MELODY_COUNT] = {
    [JINGLE] = &jingleBellsMelody,
    [TWINKLE] = &twinkleMelody,
    [SHARK] = &babySharkMelody,
    [ROCKYOU] = &rockYouMelody,
};
static Player player = {
    .melody = &startUpMelody,
};

static uint8_t getNoteDurationTicks(const Note *n, const Melody *m) {
    if (n->div == 0) {
        return 1;
    }

    uint32_t whole = 60000UL * 4 / m->bpm;
    uint32_t dur = whole / n->div;
    uint8_t ticks = (dur + (PLAYER_INTERVAL_MS / 2)) / PLAYER_INTERVAL_MS;
    return ticks < 1 ? 1 : ticks;
}

static esp_timer_handle_t nextMelodyTimer;
static esp_timer_handle_t blinkTimer;
static bool isLedOn = false;
static void blinkTimerHandler(void *arg) {
    isLedOn = !isLedOn;
    gpio_set_level(LED_PIN, isLedOn);
}

static esp_timer_handle_t playerTimer;
static void playNote(void) {
    uint16_t freq = player.melody->notes[player.currentNoteIndex].freq;
    player.noteTicks = getNoteDurationTicks(&player.melody->notes[player.currentNoteIndex], player.melody);
    if (freq > 0) {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 512);
        ESP_ERROR_CHECK(ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, player.melody->notes[player.currentNoteIndex].freq));
    } else {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    }
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void onPlayerTimer(void *arg)
{
    if (player.isPlaying == false) return;

    player.tickCount++;

    if (player.noteTicks - 1 == player.tickCount) {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
        return;
    }

    if (player.noteTicks == player.tickCount) {
        player.tickCount = 0;
        player.currentNoteIndex++;

        if (player.currentNoteIndex == player.melody->len) {
            player.isPlaying = false;
            ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
            ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
            esp_timer_start_once(nextMelodyTimer, (uint64_t)PLAYER_PAUSE_INTERVAL_MS * 1000);
            return;
        }

        playNote();
    }
}

static void play(void)
{
    player.tickCount = 0;
    player.currentNoteIndex = 0;
    player.isPlaying = true;
    playNote();
}

static void playNext(void) {
    player.melody = playlist[player.songIndex];
    play();
    player.songIndex = (player.songIndex + 1) % MELODY_COUNT;
}

static void onNextMelody(void *arg) {
    playNext();
}

void app_main(void)
{
    gpio_config_t conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = ((1ULL << LED_PIN)),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE
    };
    gpio_config(&conf);

    ledc_timer_config_t timer_config = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = NOTE_C4,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    ledc_channel_config_t channel_config = {
        .gpio_num = 18,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    const esp_timer_create_args_t nextMelodyTimerArgs = {
        .callback = &onNextMelody,
        .name = "nextMelody",
    };
    ESP_ERROR_CHECK(esp_timer_create(&nextMelodyTimerArgs, &nextMelodyTimer));

    const esp_timer_create_args_t playerTimerArgs = {
        .callback = &onPlayerTimer,
        .name = "player",
    };
    ESP_ERROR_CHECK(esp_timer_create(&playerTimerArgs, &playerTimer));

    play();
    ESP_ERROR_CHECK(esp_timer_start_periodic(playerTimer, (uint64_t)PLAYER_INTERVAL_MS * 1000));

    const esp_timer_create_args_t ledTimerArgs = {
        .callback = &blinkTimerHandler,
        .name = "blink",
    };
    ESP_ERROR_CHECK(esp_timer_create(&ledTimerArgs, &blinkTimer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(blinkTimer, (uint64_t)BLINK_PERIOD_MS * 1000));
}