// Unit tests for the Corsair Darkstar input handling in keymap.c and keymap_patch.c:
//   - process_input_urb(): tilt gesture reports become a press and release of the
//     tiltforward/tiltback/tiltleft/tiltright virtual keys, wired and over Slipstream
//   - corsair_bragi_mousecopy(): Darkstar button mapping, which must not touch the tilt keys
//   - patchkeys(): the Darkstar key names, and the 13th mouse light zone, which is an empty
//     slot in the shared key table until the Darkstar patch names it
//   - notify_darkstar_activity(): an "activity" line on movement or scrolling, at most once
//     a second, Darkstar in software mode only (drives the GUI's light timeouts)
//
// Where the expected values come from:
//   - the gesture report (64 bytes, 00/01 09 00 01 <direction 0-3>) and the direction
//     order forward / backward / left / right: the owner's USB analysis and hardware checks
//     of all four gestures, wired and over Slipstream (commit 07ceaca0);
//   - the tilt key slots 243-246 and names: the daemon's own key table (keymap_patch.c),
//     which is the interface the GUI binds to;
//   - the button names behind each report bit and the missing wheel byte: only the code and
//     its comments. Those tests are characterization tests (tests/README.md, needs review);
//   - the "activity" line, its once-a-second limit and what counts as activity (movement,
//     scrolling): the battery lights section of src/daemon/darkstar-gestures.md, which follows
//     the owner's darkstar-battery.py (activity = relative motion, scrolling, buttons).
//
// keymap.c is compiled into this file unchanged; keymap_patch.c is linked alongside.
// Its dependencies (locks, notification handling, OS input) are replaced by the fakes below.

#include "keymap.c"
#include "keymap_patch.h"
#include "test_common.h"

#include <stdarg.h>

// ---------------------------------------------------------------------------
// Fakes
//
// OS input (inputupdate)
//   Models:      records every call with the state of the four tilt keys, the device
//                and whether that device's input mutex was held.
//   Source:      input.c, inputupdate() reads kb->input under imutex(kb).
//   Not modelled: uinput events, key repeat, bindings.
//   Strict:      a call without the device's input mutex held fails the test.
//   Confidence:  high (call contract only).
//
// Locks (queued_mutex_lock / unlock)
//   Models:      lock depth per input mutex.
//   Strict:      unlocking a mutex that is not locked fails the test; the after-each check
//                fails a test that leaves one locked.
//
// Bragi notifications (bragi_process_notification)
//   Strict:      only the test that sends a notification report may reach it.
//
// Notify output (nprintf)
//   Models:      records the node and text of every line.
//   Source:      notify.c (node -1 = every open node).
//   Strict:      a node other than -1 or 0..OUTFIFO_MAX-1 fails the test.
//
// The receiver/child and interrupt mutexes are real pthread objects (no fake).
// ---------------------------------------------------------------------------

usbdevice keyboard[DEV_MAX];
queued_mutex_t inputmutex[DEV_MAX];
pthread_mutex_t childrenmutex[DEV_MAX];
pthread_mutex_t interruptmutex[DEV_MAX];
pthread_cond_t interruptcond[DEV_MAX];

#define TILT_FORWARD 243
#define TILT_RIGHT   244
#define TILT_LEFT    245
#define TILT_BACK    246

static int keybit(const uchar* keys, int index){
    return (keys[index / 8] >> (index % 8)) & 1;
}

// Every inputupdate() call, with the state of the four tilt keys at that moment
typedef struct {
    usbdevice* kb;
    int tilt[4];    // forward, right, left, back
} update_call;
static update_call updates[16];
static int update_count;
static int notification_count;
static int notification_allowed;
static int imutex_depth[DEV_MAX];
static int notify_count;
static int notify_node;
static char notify_text[64];

void nprintf(usbdevice* kb, int nodenumber, usbmode* mode, const char* format, ...){
    (void)kb; (void)mode;
    if(nodenumber < -1 || nodenumber >= OUTFIFO_MAX)
        FAKE_VIOLATION("nprintf to invalid notify node %d", nodenumber);
    va_list args;
    va_start(args, format);
    vsnprintf(notify_text, sizeof(notify_text), format, args);
    va_end(args);
    notify_node = nodenumber;
    notify_count++;
}

void inputupdate(usbdevice* kb){
    if(!imutex_depth[INDEX_OF(kb, keyboard)])
        FAKE_VIOLATION("inputupdate for ckb%d without its input mutex", INDEX_OF(kb, keyboard));
    if(update_count < 16){
        updates[update_count].kb = kb;
        for(int i = 0; i < 4; i++)
            updates[update_count].tilt[i] = keybit(kb->input.keys, TILT_FORWARD + i);
    }
    update_count++;
}

void bragi_process_notification(usbdevice* kb, usbdevice* subkb, const uchar* const buffer){
    (void)kb; (void)subkb; (void)buffer;
    if(!notification_allowed)
        FAKE_VIOLATION("unexpected Bragi notification");
    notification_count++;
}

void queued_mutex_lock(queued_mutex_t* mutex){
    if(mutex >= inputmutex && mutex < inputmutex + DEV_MAX)
        imutex_depth[mutex - inputmutex]++;
}

void queued_mutex_unlock(queued_mutex_t* mutex){
    if(mutex >= inputmutex && mutex < inputmutex + DEV_MAX){
        if(!imutex_depth[mutex - inputmutex])
            FAKE_VIOLATION("input mutex %d unlocked while not locked", (int)(mutex - inputmutex));
        else
            imutex_depth[mutex - inputmutex]--;
    }
}

static void check_fakes_after_test(void){
    for(int i = 0; i < DEV_MAX; i++){
        if(imutex_depth[i])
            FAKE_VIOLATION("input mutex %d left locked by the test", i);
        imutex_depth[i] = 0;
    }
    notification_allowed = 0;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static void reset(void){
    memset(keyboard, 0, sizeof(keyboard));
    update_count = 0;
    notification_count = 0;
    notification_allowed = 0;
    memset(imutex_depth, 0, sizeof(imutex_depth));
    memset(darkstar_activity_sent, 0, sizeof(darkstar_activity_sent));
    notify_count = 0;
    notify_node = -2;
    notify_text[0] = 0;
    for(int i = 0; i < DEV_MAX; i++){
        pthread_mutex_init(&childrenmutex[i], NULL);
        pthread_mutex_init(&interruptmutex[i], NULL);
        pthread_cond_init(&interruptcond[i], NULL);
    }
}

static usbdevice* make_mouse(int index, ushort product){
    usbdevice* kb = &keyboard[index];
    kb->vendor = V_CORSAIR;
    kb->product = product;
    kb->protocol = PROTO_BRAGI;
    kb->active = 1;
    kb->out_ep_packet_size = 64;
    kb->bragi_in_ep = 0x84;
    return kb;
}

// Sends a 64-byte Darkstar gesture report from endpoint 0x82
static void send_gesture(usbdevice* kb, uchar prefix, uchar b2, uchar b3, uchar direction, int urblen){
    uchar buf[64] = {0};
    buf[0] = prefix;
    buf[1] = 0x09;
    buf[2] = b2;
    buf[3] = b3;
    buf[4] = direction;
    process_input_urb(kb, buf, urblen, 0x82);
}

static int any_tilt_pressed(void){
    for(int c = 0; c < update_count && c < 16; c++)
        for(int i = 0; i < 4; i++)
            if(updates[c].tilt[i])
                return 1;
    return 0;
}

// Report direction -> index of its key in update_call.tilt (forward, right, left, back)
static const int direction_key[4] = {0, 3, 2, 1};

// ---------------------------------------------------------------------------
// Gesture reports
// ---------------------------------------------------------------------------

static void test_slot_numbers_match_the_daemon_keymap(void){
    CHECK_INT(MOUSE_BUTTON_FIRST + 18, TILT_FORWARD);
    CHECK_INT(MOUSE_BUTTON_FIRST + 19, TILT_RIGHT);
    CHECK_INT(MOUSE_BUTTON_FIRST + 20, TILT_LEFT);
    CHECK_INT(MOUSE_BUTTON_FIRST + 21, TILT_BACK);
}

static void check_press_then_release(usbdevice* target, int direction){
    // A press, then the final update of the packet releases it
    CHECK_INT(update_count, 2);
    for(int c = 0; c < 2; c++)
        CHECK(updates[c].kb == target);
    for(int i = 0; i < 4; i++){
        CHECK_INT(updates[0].tilt[i], i == direction_key[direction]);
        CHECK_INT(updates[1].tilt[i], 0);
    }
}

static void test_wired_gestures_press_and_release_each_tilt_key(void){
    for(int dir = 0; dir < 4; dir++){
        reset();
        usbdevice* kb = make_mouse(1, P_DARKSTAR);
        send_gesture(kb, 0x00, 0x00, 0x01, (uchar)dir, 64);
        check_press_then_release(kb, dir);
    }
}

static void test_wireless_prefix_is_accepted(void){
    for(int dir = 0; dir < 4; dir++){
        reset();
        usbdevice* kb = make_mouse(1, P_DARKSTAR);
        send_gesture(kb, 0x01, 0x00, 0x01, (uchar)dir, 64);
        check_press_then_release(kb, dir);
    }
}

static void test_gestures_through_receiver_go_to_the_mouse(void){
    for(int dir = 0; dir < 4; dir++){
        reset();
        usbdevice* dongle = make_mouse(1, P_DARKSTAR_W);
        usbdevice* child = make_mouse(2, P_DARKSTAR);
        child->parent = dongle;
        dongle->children[0] = child;
        // Device id 1 in the low bits of the first byte selects children[0]
        send_gesture(dongle, 0x01, 0x00, 0x01, (uchar)dir, 64);
        check_press_then_release(child, dir);
        for(int i = 0; i < 4; i++)
            CHECK_INT(keybit(dongle->input.keys, TILT_FORWARD + i), 0);
    }
}

static void test_non_gesture_reports_never_press_tilt_keys(void){
    struct { uchar prefix, b2, b3, dir; int len; } cases[] = {
        {0x00, 0x00, 0x01, 0x04, 64},   // unknown direction
        {0x00, 0x00, 0x01, 0xff, 64},
        {0x00, 0x01, 0x01, 0x00, 64},   // wrong byte 2
        {0x00, 0x00, 0x00, 0x00, 64},   // wrong byte 3
        {0x00, 0x00, 0x02, 0x00, 64},
        {0x02, 0x00, 0x01, 0x00, 64},   // wrong prefix
        {0x00, 0x00, 0x01, 0x00, 32},   // wrong length
    };
    for(size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++){
        reset();
        usbdevice* kb = make_mouse(1, P_DARKSTAR);
        send_gesture(kb, cases[i].prefix, cases[i].b2, cases[i].b3, cases[i].dir, cases[i].len);
        if(any_tilt_pressed())
            fprintf(stderr, "  case %zu pressed a tilt key\n", i);
        CHECK(!any_tilt_pressed());
    }
}

static void test_other_mice_ignore_gesture_shaped_reports(void){
    static const ushort others[] = {P_M55_RGB_PRO, P_KATAR_PRO, P_SCIMITAR_ELITE_BRAGI, P_DARK_CORE_RGB_PRO};
    for(size_t i = 0; i < sizeof(others) / sizeof(*others); i++){
        reset();
        usbdevice* kb = make_mouse(1, others[i]);
        send_gesture(kb, 0x00, 0x00, 0x01, 0x00, 64);
        CHECK(!any_tilt_pressed());
    }
}

static void test_gestures_ignored_in_hardware_mode(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    kb->active = 0;
    send_gesture(kb, 0x00, 0x00, 0x01, 0x00, 64);
    CHECK(!any_tilt_pressed());
}

static void test_command_and_notification_reports_are_not_gestures(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    uchar buf[64] = {0x00, BRAGI_INPUT_NOTIFY, 0x00, 0x01, 0x00};
    notification_allowed = 1;
    process_input_urb(kb, buf, 64, 0x82);
    notification_allowed = 0;
    CHECK_INT(notification_count, 1);
    CHECK_INT(update_count, 0);

    // Replies on the Bragi command endpoint go to the waiting command instead
    uchar reply[64] = {0x00, 0x09, 0x00, 0x01, 0x00};
    process_input_urb(kb, reply, 64, kb->bragi_in_ep);
    CHECK_INT(update_count, 0);
    CHECK(!memcmp(kb->interruptbuf, reply, 64));
}

// Hardware mode (no GUI connected: the daemon keeps the mouse inactive). A tilt report is
// not mouse input and must change nothing (formerly known issues KI-1 / KI-2: it was read as
// a HID mouse report). Whether the mouse sends tilt reports in hardware mode at all has not
// been checked on hardware.
static usbdevice* hw_mode_mouse(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    kb->active = 0;
    kb->input.rel_x = kb->input.rel_y = 0;
    return kb;
}

// A held button stays held; the report does not move the pointer (was KI-1)
static void test_hw_mode_wired_tilt_report_changes_no_buttons_or_movement(void){
    usbdevice* kb = hw_mode_mouse();
    SET_KEYBIT(kb->input.keys, MOUSE_BUTTON_FIRST + 1);   // right button held
    send_gesture(kb, 0x00, 0x00, 0x01, 0x03, 64);
    CHECK(keybit(kb->input.keys, MOUSE_BUTTON_FIRST + 1));
    CHECK_INT(kb->input.rel_x, 0);
    CHECK_INT(kb->input.rel_y, 0);
}

// With no button held, a wireless tilt report presses none (was KI-2)
static void test_hw_mode_wireless_tilt_report_does_not_click(void){
    usbdevice* kb = hw_mode_mouse();
    send_gesture(kb, 0x01, 0x00, 0x01, 0x00, 64);
    CHECK(!keybit(kb->input.keys, MOUSE_BUTTON_FIRST + 0));
    for(int k = MOUSE_BUTTON_FIRST; k < N_KEYS_INPUT; k++)
        CHECK(!keybit(kb->input.keys, k));
}

// The hardware-mode fix must not swallow ordinary mouse reports: a standard HID report
// (byte 0 buttons, bytes 4-7 movement, as hid_mouse_translate reads it) is still applied
static void test_hw_mode_ordinary_mouse_report_is_still_read(void){
    usbdevice* kb = hw_mode_mouse();
    uchar buf[9] = {0x01, 0x00, 0x00, 0x00, 0x05, 0x00, 0xfd, 0xff, 0x00};
    process_input_urb(kb, buf, sizeof(buf), 0x81);
    CHECK(keybit(kb->input.keys, MOUSE_BUTTON_FIRST + 0));
    CHECK_INT(kb->input.rel_x, 5);
    CHECK_INT(kb->input.rel_y, -3);
}

// ---------------------------------------------------------------------------
// Activity notifications (battery lights)
// ---------------------------------------------------------------------------

// A Darkstar software-mode movement report (not a button or gesture report): bytes 4-7
// relative x / y, byte 8 the wheel (the Darkstar is in SW_PKT_HAS_NO_WHEEL)
static void send_motion(usbdevice* kb, int dx, int dy, int wheel){
    uchar buf[16] = {0x00, 0x00};
    buf[4] = (uchar)(dx & 0xff); buf[5] = (uchar)((dx >> 8) & 0xff);
    buf[6] = (uchar)(dy & 0xff); buf[7] = (uchar)((dy >> 8) & 0xff);
    buf[8] = (uchar)wheel;
    process_input_urb(kb, buf, sizeof(buf), 0x81);
}

static void test_movement_on_an_active_darkstar_notifies_activity(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    send_motion(kb, 5, 0, 0);
    CHECK_INT(notify_count, 1);
    CHECK_INT(notify_node, -1);
    CHECK_STR(notify_text, "activity\n");
}

static void test_scrolling_notifies_activity(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    send_motion(kb, 0, 0, 1);
    CHECK_INT(notify_count, 1);
}

static void test_activity_is_sent_at_most_once_a_second(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    for(int i = 0; i < 20; i++)
        send_motion(kb, 1, -1, 0);
    CHECK_INT(notify_count, 1);
}

static void test_activity_limit_is_per_device(void){
    reset();
    usbdevice* first = make_mouse(1, P_DARKSTAR);
    usbdevice* second = make_mouse(2, P_DARKSTAR);
    send_motion(first, 3, 0, 0);
    send_motion(second, 3, 0, 0);
    CHECK_INT(notify_count, 2);
}

static void test_reports_without_movement_send_no_activity(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    send_motion(kb, 0, 0, 0);
    send_gesture(kb, 0x00, 0x00, 0x01, 0x00, 64);
    CHECK_INT(notify_count, 0);
}

static void test_other_mice_send_no_activity(void){
    reset();
    usbdevice* kb = make_mouse(1, P_KATAR_PRO);
    send_motion(kb, 5, 5, 0);
    CHECK_INT(notify_count, 0);
}

static void test_hardware_mode_sends_no_activity(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    kb->active = 0;
    uchar buf[9] = {0x00, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00};
    process_input_urb(kb, buf, sizeof(buf), 0x81);
    CHECK_INT(kb->input.rel_x, 5);
    CHECK_INT(notify_count, 0);
}

// ---------------------------------------------------------------------------
// Button mapping
// ---------------------------------------------------------------------------

static void send_buttons(usbdevice* kb, unsigned int mask){
    // Header 0x00 0x02, then two bytes of button bits
    uchar buf[64] = {0x00, BRAGI_INPUT_HID, (uchar)(mask & 0xff), (uchar)(mask >> 8)};
    corsair_bragi_mousecopy(kb, &kb->input, buf);
}

// Characterization: the key each report bit presses, by name in the device's key table.
// The physical button behind each bit comes only from the comments of darkstar_lut.
static void characterization_each_button_bit_presses_its_named_key(void){
    static const char* const expected[15] = {
        "mouse1",   // left
        "mouse2",   // right
        "mouse3",   // middle
        "wheellf",  // scroll left
        "wheelrg",  // scroll right
        "thumb2",   // thumb leftmost
        "thumb1",   // thumb bottom left
        "thumb5",   // thumb right
        "thumb6",   // thumb bottom right
        "thumb3",   // thumb top left
        "thumb4",   // thumb top right
        "dpiup",
        "dpidn",
        "profup",
        "profdn",
    };
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    patchkeys(kb);
    for(int bit = 0; bit < 15; bit++){
        memset(kb->input.keys, 0, sizeof(kb->input.keys));
        send_buttons(kb, 1u << bit);
        int pressed = -1, count = 0;
        for(int k = 0; k < N_KEYS_INPUT; k++){
            if(keybit(kb->input.keys, k)){
                pressed = k;
                count++;
            }
        }
        CHECK_INT(count, 1);
        if(count == 1){
            const char* name = kb->keymap[pressed].name;
            if(!name || strcmp(name, expected[bit]))
                fprintf(stderr, "  bit %d pressed \"%s\", expected \"%s\"\n", bit, name ? name : "(none)", expected[bit]);
            CHECK(name && !strcmp(name, expected[bit]));
        }
    }
}

static void test_button_reports_leave_tilt_keys_alone(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    // Tilt keys set: a button report (all released, then all pressed) must not clear them
    for(int i = 0; i < 4; i++)
        SET_KEYBIT(kb->input.keys, TILT_FORWARD + i);
    send_buttons(kb, 0x0000);
    send_buttons(kb, 0xffff);
    for(int i = 0; i < 4; i++)
        CHECK_INT(keybit(kb->input.keys, TILT_FORWARD + i), 1);

    // ...and must not set them either, including the unused 16th bit that maps to slot 246
    memset(kb->input.keys, 0, sizeof(kb->input.keys));
    send_buttons(kb, 0xffff);
    for(int i = 0; i < 4; i++)
        CHECK_INT(keybit(kb->input.keys, TILT_FORWARD + i), 0);
}

// Characterization: the Darkstar is in the SW_PKT_HAS_NO_WHEEL list, so the byte after the
// buttons is not read as the wheel (the wheel arrives in the standard HID report instead).
static void characterization_darkstar_report_has_no_wheel_byte(void){
    reset();
    usbdevice* kb = make_mouse(1, P_DARKSTAR);
    kb->input.whl_rel_y = 0;
    uchar buf[64] = {0x00, BRAGI_INPUT_HID, 0x00, 0x00, 0x7f};
    corsair_bragi_mousecopy(kb, &kb->input, buf);
    CHECK_INT(kb->input.whl_rel_y, 0);
}

// ---------------------------------------------------------------------------
// Key names
// ---------------------------------------------------------------------------

static void test_patch_names_the_tilt_keys(void){
    static const ushort products[] = {P_DARKSTAR, P_DARKSTAR_W};
    for(size_t p = 0; p < 2; p++){
        reset();
        usbdevice* kb = make_mouse(1, products[p]);
        patchkeys(kb);
        static const char* names[4] = {"tiltforward", "tiltright", "tiltleft", "tiltback"};
        for(int i = 0; i < 4; i++){
            const key* k = &kb->keymap[TILT_FORWARD + i];
            CHECK(k->name && !strcmp(k->name, names[i]));
            CHECK_INT(k->led, -1);
            CHECK_INT(k->scan, KEY_CORSAIR);
            // Each name appears exactly once in the device's keymap
            int count = 0;
            for(size_t j = 0; j < N_KEYS_EXTENDED; j++)
                if(kb->keymap[j].name && !strcmp(kb->keymap[j].name, names[i]))
                    count++;
            CHECK_INT(count, 1);
        }
        CHECK(kb->keymap[247].name && !strcmp(kb->keymap[247].name, "profup"));
    }
}

static void test_other_mice_have_no_tilt_keys(void){
    reset();
    usbdevice* kb = make_mouse(1, P_M55_RGB_PRO);
    patchkeys(kb);
    for(size_t j = 0; j < N_KEYS_EXTENDED; j++)
        CHECK(!kb->keymap[j].name || strncmp(kb->keymap[j].name, "tilt", 4));
}

// The 13th mouse light zone (LED_MOUSE + 12) only exists on the Darkstar. In the shared key
// table it must be an empty slot like the others (no name, no light, no key), not a
// zero-filled entry pointing at light 0; the Darkstar patch then names it dpiw2.
static void test_extra_mouse_zone_is_an_empty_slot_until_patched(void){
    reset();
    const int slot = LED_MOUSE + 12;
    CHECK(slot == N_KEYS_EXTENDED - 1);
    CHECK(keymap[slot].name == NULL);
    CHECK_INT(keymap[slot].led, -1);
    CHECK_INT(keymap[slot].scan, KEY_NONE);

    usbdevice* m55 = make_mouse(1, P_M55_RGB_PRO);
    patchkeys(m55);
    CHECK(m55->keymap[slot].name == NULL);
    CHECK_INT(m55->keymap[slot].led, -1);

    usbdevice* darkstar = make_mouse(2, P_DARKSTAR);
    patchkeys(darkstar);
    CHECK(darkstar->keymap[slot].name && !strcmp(darkstar->keymap[slot].name, "dpiw2"));
    CHECK_INT(darkstar->keymap[slot].led, LED_MOUSE + 12);
}

int main(void){
    test_after_each = check_fakes_after_test;
    RUN_TEST(test_slot_numbers_match_the_daemon_keymap);
    RUN_TEST(test_wired_gestures_press_and_release_each_tilt_key);
    RUN_TEST(test_wireless_prefix_is_accepted);
    RUN_TEST(test_gestures_through_receiver_go_to_the_mouse);
    RUN_TEST(test_non_gesture_reports_never_press_tilt_keys);
    RUN_TEST(test_other_mice_ignore_gesture_shaped_reports);
    RUN_TEST(test_gestures_ignored_in_hardware_mode);
    RUN_TEST(test_command_and_notification_reports_are_not_gestures);
    RUN_TEST(test_hw_mode_wired_tilt_report_changes_no_buttons_or_movement);
    RUN_TEST(test_hw_mode_wireless_tilt_report_does_not_click);
    RUN_TEST(test_hw_mode_ordinary_mouse_report_is_still_read);
    RUN_TEST(test_movement_on_an_active_darkstar_notifies_activity);
    RUN_TEST(test_scrolling_notifies_activity);
    RUN_TEST(test_activity_is_sent_at_most_once_a_second);
    RUN_TEST(test_activity_limit_is_per_device);
    RUN_TEST(test_reports_without_movement_send_no_activity);
    RUN_TEST(test_other_mice_send_no_activity);
    RUN_TEST(test_hardware_mode_sends_no_activity);
    RUN_CHARACTERIZATION(characterization_each_button_bit_presses_its_named_key);
    RUN_TEST(test_button_reports_leave_tilt_keys_alone);
    RUN_CHARACTERIZATION(characterization_darkstar_report_has_no_wheel_byte);
    RUN_TEST(test_patch_names_the_tilt_keys);
    RUN_TEST(test_other_mice_have_no_tilt_keys);
    RUN_TEST(test_extra_mouse_zone_is_an_empty_slot_until_patched);
    return TEST_SUMMARY();
}
