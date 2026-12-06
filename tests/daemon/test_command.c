// Unit tests for the "gesture" routing in readcmd() (command.c):
//   - "gesture" words reach cmd_gesture_bragi() with the "@N" notify node and the word;
//   - the command table stays aligned after "gesture" was inserted before "delay"
//     (a neighbouring command still reaches its own handler);
//   - "gesture" is answered even for a device that needs a firmware update, where other
//     commands are dropped.
//
// Where the expected values come from: the command syntax "@<notify> gesture <request>" in
// src/daemon/darkstar-gestures.md, and readcmd()'s documented word handling (a command
// word applies to every following word until the next command word).
//
// command.c is compiled into this file unchanged.

#include "command.c"
#include "test_common.h"

// ---------------------------------------------------------------------------
// Fakes
//
// cmd_gesture_bragi, mknotifynode, rmnotifynode, vtable get / updatergb / updatedpi
//   Models:      record each call (device, notify node, word).
//   Source:      the prototypes in device.h, devnode.h and command.h.
//   Strict:      usb_tryreset (only reached when a device call fails, which the fakes never
//                do) fails the test. Every other vtable entry is left NULL, so reaching one
//                crashes the test program.
//   Confidence:  high (call contract only).
// ---------------------------------------------------------------------------

usbdevice keyboard[DEV_MAX];
queued_mutex_t inputmutex[DEV_MAX];

typedef struct { usbdevice* kb; int node; char word[32]; } call;
static call gesture_calls[8], get_calls[8];
static int gesture_count, get_count, mknotify_arg, rmnotify_arg, updatergb_count, updatedpi_count;

void cmd_gesture_bragi(usbdevice* kb, int nnumber, const char* request){
    if(gesture_count < 8){
        gesture_calls[gesture_count].kb = kb;
        gesture_calls[gesture_count].node = nnumber;
        snprintf(gesture_calls[gesture_count].word, sizeof(gesture_calls[0].word), "%s", request);
    }
    gesture_count++;
}

int mknotifynode(usbdevice* kb, int notify){ (void)kb; mknotify_arg = notify; return 0; }
int rmnotifynode(usbdevice* kb, int notify){ (void)kb; rmnotify_arg = notify; return 0; }
int usb_tryreset(usbdevice* kb){ (void)kb; FAKE_VIOLATION("unexpected usb_tryreset"); return 1; }
void queued_mutex_lock(queued_mutex_t* mutex){ (void)mutex; }
void queued_mutex_unlock(queued_mutex_t* mutex){ (void)mutex; }

static void fake_get(usbdevice* kb, usbmode* mode, int notify, int key, const char* word){
    (void)mode; (void)key;
    if(get_count < 8){
        get_calls[get_count].kb = kb;
        get_calls[get_count].node = notify;
        snprintf(get_calls[get_count].word, sizeof(get_calls[0].word), "%s", word);
    }
    get_count++;
}
static int fake_updatergb(usbdevice* kb, int force){ (void)kb; (void)force; updatergb_count++; return 0; }
static int fake_updatedpi(usbdevice* kb, int force){ (void)kb; (void)force; updatedpi_count++; return 0; }

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static usbprofile profile;

static usbdevice* make_device(void){
    memset(keyboard, 0, sizeof(keyboard));
    memset(&profile, 0, sizeof(profile));
    profile.currentmode = &profile.mode[0];
    gesture_count = get_count = updatergb_count = updatedpi_count = 0;
    mknotify_arg = rmnotify_arg = -1;
    usbdevice* kb = &keyboard[1];
    kb->vendor = V_CORSAIR;
    kb->product = P_DARKSTAR;
    kb->protocol = PROTO_BRAGI;
    kb->profile = &profile;
    kb->vtable.get = fake_get;
    kb->vtable.updatergb = fake_updatergb;
    kb->vtable.updatedpi = fake_updatedpi;
    return kb;
}

static int send_line(usbdevice* kb, const char* text){
    char line[128];
    snprintf(line, sizeof(line), "%s", text);
    return readcmd(kb, line);
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

static void test_gesture_word_reaches_the_handler_with_its_notify_node(void){
    usbdevice* kb = make_device();
    CHECK_INT(send_line(kb, "@3 gesture 5:0\n"), 0);
    CHECK_INT(gesture_count, 1);
    CHECK(gesture_calls[0].kb == kb);
    CHECK_INT(gesture_calls[0].node, 3);
    CHECK_STR(gesture_calls[0].word, "5:0");
}

static void test_gesture_without_notify_node_uses_node_zero(void){
    usbdevice* kb = make_device();
    send_line(kb, "gesture 7:2:40\n");
    CHECK_INT(gesture_count, 1);
    CHECK_INT(gesture_calls[0].node, 0);
    CHECK_STR(gesture_calls[0].word, "7:2:40");
}

static void test_each_following_word_is_one_request(void){
    usbdevice* kb = make_device();
    send_line(kb, "@2 gesture 1:0 2:1\n");
    CHECK_INT(gesture_count, 2);
    CHECK_STR(gesture_calls[0].word, "1:0");
    CHECK_STR(gesture_calls[1].word, "2:1");
    CHECK_INT(gesture_calls[1].node, 2);
}

static void test_neighbouring_commands_keep_their_handlers(void){
    usbdevice* kb = make_device();
    send_line(kb, "notifyon 4\n");
    CHECK_INT(mknotify_arg, 4);
    send_line(kb, "notifyoff 4\n");
    CHECK_INT(rmnotify_arg, 4);
    send_line(kb, "@5 get :hwprofileid\n");
    CHECK_INT(get_count, 1);
    CHECK_INT(get_calls[0].node, 5);
    CHECK_STR(get_calls[0].word, ":hwprofileid");
    // None of them reached the gesture handler
    CHECK_INT(gesture_count, 0);
}

static void test_other_words_do_not_reach_the_gesture_handler(void){
    usbdevice* kb = make_device();
    send_line(kb, "gestures 1:0\n");
    send_line(kb, "@1 get gesture\n");
    CHECK_INT(gesture_count, 0);
}

static void test_gesture_is_answered_when_firmware_update_is_needed(void){
    usbdevice* kb = make_device();
    kb->needs_fw_update = true;
    kb->features = FEAT_FWUPDATE | FEAT_FWVERSION;
    send_line(kb, "@1 gesture 3:0 @1 get :hwprofileid\n");
    CHECK_INT(gesture_count, 1);
    CHECK_STR(gesture_calls[0].word, "3:0");
    // Other commands are dropped for such a device, and no device update runs
    CHECK_INT(get_count, 0);
    CHECK_INT(updatergb_count, 0);
}

int main(void){
    RUN_TEST(test_gesture_word_reaches_the_handler_with_its_notify_node);
    RUN_TEST(test_gesture_without_notify_node_uses_node_zero);
    RUN_TEST(test_each_following_word_is_one_request);
    RUN_TEST(test_neighbouring_commands_keep_their_handlers);
    RUN_TEST(test_other_words_do_not_reach_the_gesture_handler);
    RUN_TEST(test_gesture_is_answered_when_firmware_update_is_needed);
    return TEST_SUMMARY();
}
