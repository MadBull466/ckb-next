// Unit tests for the Corsair Darkstar tilt gesture code in device_bragi.c:
//   - cmd_gesture_bragi(): the "gesture" command (parsing, validation, replies, errors)
//   - setactive_bragi(): activation neither reads nor writes the gesture settings, so
//     gestures the user disabled stay disabled.
//
// Where the expected values come from (no value is copied from the code's own output):
//   - property ids 0xB7-0xBE and their meaning: Windows USB captures (0xB7, 0xBA) and the
//     owner's hardware checks of all eight properties (2026-12-05, wired and Slipstream);
//   - the request / reply format, statuses and their rules ("Status rules"), angle range
//     10-80 in steps of 10 and the enable values 0/1: the protocol document
//     src/daemon/darkstar-gestures.md;
//   - "activation never writes a gesture setting": the design decision recorded in the
//     same document (a deliberately disabled gesture must stay disabled).
//
// device_bragi.c is compiled into this file unchanged so its static functions can be
// called. Its dependencies (Bragi transport, locks, notify output) are replaced by the
// fakes below, which record every call.

#include "device_bragi.c"
#include "test_common.h"

#include <stdarg.h>

// ---------------------------------------------------------------------------
// Fakes
//
// Bragi property transport (bragi_get_property / bragi_set_property)
//   Models:      a device that stores one value per property; a get returns it, a set
//                replaces it. Per-property failure injection: a failed transfer or a
//                device error (fake_get_error / fake_set_error, any negative return code
//                of the real functions in bragi_common.c), and a device that acknowledges
//                a set but keeps its old value (fake_set_ignored).
//   Source:      bragi_common.c (return values: value >= 0, -1 transfer failed, -2 device
//                error); property ids 0xB7-0xBE from the Windows USB captures (0xB7, 0xBA)
//                and the owner's hardware checks of all eight on 2026-12-05, wired and
//                Slipstream (src/daemon/darkstar-gestures.md).
//   Not modelled: packet bytes, timing, retries, the receiver forwarding to a child.
//   Strict:      a get of any property other than 0xB7-0xBE, or a set of any property
//                other than BRAGI_MODE and 0xB7-0xBE, fails the test (the code under test
//                has no reason to touch other properties).
//   Confidence:  high for the call contract; the device behaviour is what the hardware
//                checks showed.
//
// Locks (queued_mutex_lock / unlock)
//   Models:      lock depth of the input mutexes; the device mutexes are accepted.
//   Strict:      unlocking a mutex that is not locked fails the test; the after-each check
//                fails a test that leaves an input mutex locked.
//   Confidence:  high (only lock order and balance, no threads).
//
// Notify output (nprintf)
//   Models:      captures the formatted text and the node of the last call.
//   Strict:      a node outside 0..OUTFIFO_MAX-1 fails the test.
//
// Everything else device_bragi.c links against (USB transfer, handles, receiver child
// scan, random numbers) must not be reached by the code under test: each fails the test.
// bragi_open_handle / bragi_close_handle and clear_input_and_rgb are reached by
// setactive_bragi() and are accepted.
// ---------------------------------------------------------------------------

usbdevice keyboard[DEV_MAX];
queued_mutex_t devmutex[DEV_MAX];
queued_mutex_t inputmutex[DEV_MAX];

// Simulated device properties, indexed by Bragi property id
static int64_t fake_prop[256];
// Make the next get/set of a property fail (value is the return code, 0 = succeed)
static int64_t fake_get_error[256];
static int fake_set_error[256];
// Device acknowledges the write but keeps its old value
static int fake_set_ignored[256];

typedef struct {
    char op;            // 'g' = get, 's' = set
    usbdevice* kb;
    uchar prop;
    int value;
    int imutex_held;    // input lock held during the transfer?
} io_call;
static io_call io_log[64];
static int io_count;

static int imutex_depth[DEV_MAX];
static int nprintf_imutex_held;
static char notify_out[256];
static int notify_node;
static int notify_calls;

static int is_gesture_property(uchar prop){
    return prop >= 0xB7 && prop <= 0xBE;
}

static int any_imutex_held(void){
    for(int i = 0; i < DEV_MAX; i++)
        if(imutex_depth[i])
            return 1;
    return 0;
}

static void record_io(char op, usbdevice* kb, uchar prop, int value){
    if(io_count < (int)(sizeof(io_log) / sizeof(io_log[0])))
        io_log[io_count] = (io_call){op, kb, prop, value, any_imutex_held()};
    io_count++;
}

// Last Darkstar input, as keymap.c would report it
static int64_t fake_last_input_ms;
int64_t darkstar_last_input_ms(const usbdevice* kb){
    (void)kb;
    return fake_last_input_ms;
}

int64_t bragi_get_property(usbdevice* kb, const uchar prop){
    if(!is_gesture_property(prop))
        FAKE_VIOLATION("unexpected get of Bragi property 0x%02x", prop);
    record_io('g', kb, prop, 0);
    if(fake_get_error[prop])
        return fake_get_error[prop];
    return fake_prop[prop];
}

int bragi_set_property(usbdevice* kb, const uchar prop, const ushort val){
    if(!is_gesture_property(prop) && prop != BRAGI_MODE)
        FAKE_VIOLATION("unexpected set of Bragi property 0x%02x", prop);
    record_io('s', kb, prop, val);
    if(fake_set_error[prop])
        return fake_set_error[prop];
    if(!fake_set_ignored[prop])
        fake_prop[prop] = val;
    return 0;
}

void nprintf(usbdevice* kb, int nodenumber, usbmode* mode, const char* format, ...){
    (void)kb; (void)mode;
    if(nodenumber < 0 || nodenumber >= OUTFIFO_MAX)
        FAKE_VIOLATION("nprintf to invalid notify node %d", nodenumber);
    va_list args;
    va_start(args, format);
    vsnprintf(notify_out, sizeof(notify_out), format, args);
    va_end(args);
    notify_node = nodenumber;
    notify_calls++;
    nprintf_imutex_held = any_imutex_held();
}

void queued_mutex_lock(queued_mutex_t* mutex){
    if(mutex >= inputmutex && mutex < inputmutex + DEV_MAX)
        imutex_depth[mutex - inputmutex]++;
}

void queued_mutex_unlock(queued_mutex_t* mutex){
    if(mutex >= inputmutex && mutex < inputmutex + DEV_MAX){
        if(imutex_depth[mutex - inputmutex] == 0)
            FAKE_VIOLATION("input mutex %d unlocked while not locked", (int)(mutex - inputmutex));
        else
            imutex_depth[mutex - inputmutex]--;
    }
}

// Reached by setactive_bragi()
void clear_input_and_rgb(usbdevice* kb, const int active){ (void)kb; (void)active; }
int bragi_close_handle(usbdevice* kb, uchar handle){ (void)kb; (void)handle; return 0; }
int bragi_open_handle(usbdevice* kb, uchar handle, ushort resource){ (void)kb; (void)handle; (void)resource; return 0; }

// Must not be reached by the code under test
uint32_t bragi_read_from_handle(usbdevice* kb, uchar handle, uchar** data){
    // Like the real function, which sets *data to NULL before anything else
    (void)kb; (void)handle; *data = NULL; FAKE_VIOLATION("unexpected bragi_read_from_handle"); return 0;
}
int bragi_write_to_handle(usbdevice* kb, uchar* pkt, uchar handle, size_t buf_len, uint32_t data_len){
    (void)kb; (void)pkt; (void)handle; (void)buf_len; (void)data_len; FAKE_VIOLATION("unexpected bragi_write_to_handle"); return 0;
}
void bragi_update_dongle_subdevs(usbdevice* kb, int prop){ (void)kb; (void)prop; FAKE_VIOLATION("unexpected bragi_update_dongle_subdevs"); }
int updatergb_keyboard_bragi_alt(usbdevice* kb, int force){ (void)kb; (void)force; FAKE_VIOLATION("unexpected updatergb_keyboard_bragi_alt"); return 0; }
ssize_t ckb_generate_random(size_t size, unsigned char* data){ memset(data, 0, size); FAKE_VIOLATION("unexpected ckb_generate_random"); return (ssize_t)size; }
int _usbrecv(usbdevice* kb, void* out_msg, size_t msg_len, uchar* in_msg, const char* file, int line){
    (void)kb; (void)out_msg; (void)msg_len; (void)in_msg; (void)file; (void)line; FAKE_VIOLATION("unexpected raw USB transfer"); return 0;
}

// After every test: no input mutex may be left locked
static void check_fakes_after_test(void){
    for(int i = 0; i < DEV_MAX; i++){
        if(imutex_depth[i])
            FAKE_VIOLATION("input mutex %d left locked by the test", i);
        imutex_depth[i] = 0;
    }
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static const uchar angle_props[4]  = {0xB7, 0xB8, 0xB9, 0xBA};   // forward, backward, left, right
static const uchar enable_props[4] = {0xBB, 0xBC, 0xBD, 0xBE};
static pthread_t dummy_pollthread;

static void reset_fakes(void){
    memset(keyboard, 0, sizeof(keyboard));
    memset(fake_prop, 0, sizeof(fake_prop));
    memset(fake_get_error, 0, sizeof(fake_get_error));
    memset(fake_set_error, 0, sizeof(fake_set_error));
    memset(fake_set_ignored, 0, sizeof(fake_set_ignored));
    io_count = 0;
    memset(imutex_depth, 0, sizeof(imutex_depth));
    nprintf_imutex_held = 0;
    notify_out[0] = 0;
    notify_node = -1;
    notify_calls = 0;
    // A typical configuration: angles 40/20/20/30, all enabled
    fake_prop[0xB7] = 40; fake_prop[0xB8] = 20; fake_prop[0xB9] = 20; fake_prop[0xBA] = 30;
    for(int i = 0; i < 4; i++)
        fake_prop[enable_props[i]] = 1;
}

static usbdevice* make_device(int index, ushort product, usbdevice* parent){
    usbdevice* kb = &keyboard[index];
    kb->vendor = V_CORSAIR;
    kb->product = product;
    kb->protocol = PROTO_BRAGI;
    kb->active = 1;
    kb->parent = parent;
    // Never start the real poll thread from setactive_bragi()
    kb->pollthread = &dummy_pollthread;
    return kb;
}

// Sends one gesture request and returns the reply ("" if there was none)
static const char* request(usbdevice* kb, int node, const char* text){
    char buf[64];
    snprintf(buf, sizeof(buf), "%s", text);
    io_count = 0;
    notify_calls = 0;
    notify_out[0] = 0;
    cmd_gesture_bragi(kb, node, buf);
    // A request is answered at most once
    CHECK(notify_calls <= 1);
    return notify_out;
}

static int count_io(char op){
    int n = 0;
    for(int i = 0; i < io_count; i++)
        n += io_log[i].op == op;
    return n;
}

static int wrote_gesture_property(void){
    for(int i = 0; i < io_count; i++)
        if(io_log[i].op == 's' && io_log[i].prop >= 0xB7 && io_log[i].prop <= 0xBE)
            return 1;
    return 0;
}

// ---------------------------------------------------------------------------
// cmd_gesture_bragi: reads
// ---------------------------------------------------------------------------

static void test_read_maps_each_field_to_its_property(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    for(int field = 0; field < 8; field++){
        const uchar prop = field % 2 ? enable_props[field / 2] : angle_props[field / 2];
        char expected[64];
        snprintf(expected, sizeof(expected), "gesture 42 %d ok %lld\n", field, (long long)fake_prop[prop]);
        char req[16];
        snprintf(req, sizeof(req), "42:%d", field);
        CHECK_STR(request(kb, 1, req), expected);
        CHECK_INT(io_count, 1);
        CHECK_INT(io_log[0].op, 'g');
        CHECK_INT(io_log[0].prop, prop);
    }
}

static void test_reply_goes_to_requested_notify_node(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    request(kb, 0, "1:0");
    CHECK_INT(notify_node, 0);
    request(kb, OUTFIFO_MAX - 1, "1:0");
    CHECK_INT(notify_node, OUTFIFO_MAX - 1);
}

static void test_request_id_is_echoed_exactly(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    CHECK_STR(request(kb, 1, "4294967295:6"), "gesture 4294967295 6 ok 30\n");
    CHECK_STR(request(kb, 1, "0000000001:6"), "gesture 0000000001 6 ok 30\n");
    CHECK_STR(request(kb, 1, "0:6"), "gesture 0 6 ok 30\n");
}

static void test_read_failure_reports_read_failed(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_get_error[0xB8] = -1;   // transfer failed
    CHECK_STR(request(kb, 1, "7:2"), "gesture 7 2 read-failed -1\n");
    fake_get_error[0xBC] = -2;   // device said not supported
    CHECK_STR(request(kb, 1, "7:3"), "gesture 7 3 read-failed -1\n");
}

static void test_angle_is_reported_as_stored_even_outside_the_range(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_prop[0xB8] = 255;
    CHECK_STR(request(kb, 1, "7:2"), "gesture 7 2 ok 255\n");
}

static void test_out_of_range_enable_value_is_not_reported(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_prop[0xBD] = 2;
    CHECK_STR(request(kb, 1, "7:5"), "gesture 7 5 read-failed -1\n");
}

// ---------------------------------------------------------------------------
// cmd_gesture_bragi: writes
// ---------------------------------------------------------------------------

static void test_every_valid_angle_is_written_and_confirmed(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    for(int dir = 0; dir < 4; dir++){
        for(int angle = 10; angle <= 80; angle += 10){
            char req[32], expected[64];
            snprintf(req, sizeof(req), "9:%d:%d", dir * 2, angle);
            snprintf(expected, sizeof(expected), "gesture 9 %d ok %d\n", dir * 2, angle);
            CHECK_STR(request(kb, 1, req), expected);
            // One write, then a read back of the same property
            CHECK_INT(io_count, 2);
            CHECK_INT(io_log[0].op, 's');
            CHECK_INT(io_log[0].prop, angle_props[dir]);
            CHECK_INT(io_log[0].value, angle);
            CHECK_INT(io_log[1].op, 'g');
            CHECK_INT(io_log[1].prop, angle_props[dir]);
        }
    }
}

static void test_enable_writes_both_states(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    for(int dir = 0; dir < 4; dir++){
        char req[32], expected[64];
        snprintf(req, sizeof(req), "3:%d:0", dir * 2 + 1);
        snprintf(expected, sizeof(expected), "gesture 3 %d ok 0\n", dir * 2 + 1);
        CHECK_STR(request(kb, 1, req), expected);
        CHECK_INT(fake_prop[enable_props[dir]], 0);
        snprintf(req, sizeof(req), "3:%d:1", dir * 2 + 1);
        snprintf(expected, sizeof(expected), "gesture 3 %d ok 1\n", dir * 2 + 1);
        CHECK_STR(request(kb, 1, req), expected);
        CHECK_INT(fake_prop[enable_props[dir]], 1);
    }
}

static void test_write_changes_only_the_selected_property(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    int64_t before[256];
    memcpy(before, fake_prop, sizeof(before));
    request(kb, 1, "1:4:70");
    for(int p = 0; p < 256; p++)
        if(p != 0xB9)
            CHECK_INT(fake_prop[p], before[p]);
    CHECK_INT(fake_prop[0xB9], 70);
}

static void test_invalid_values_are_rejected_without_io(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    static const char* bad_angles[] = {"0", "5", "9", "15", "90", "100", "010", "8", "-10", "80x", "abc", ""};
    for(size_t i = 0; i < sizeof(bad_angles) / sizeof(*bad_angles); i++){
        char req[32];
        snprintf(req, sizeof(req), "5:0:%s", bad_angles[i]);
        CHECK_STR(request(kb, 1, req), "gesture 5 0 invalid -1\n");
        CHECK_INT(io_count, 0);
    }
    static const char* bad_enables[] = {"2", "01", "10", "true", "-1", ""};
    for(size_t i = 0; i < sizeof(bad_enables) / sizeof(*bad_enables); i++){
        char req[32];
        snprintf(req, sizeof(req), "5:1:%s", bad_enables[i]);
        CHECK_STR(request(kb, 1, req), "gesture 5 1 invalid -1\n");
        CHECK_INT(io_count, 0);
    }
    // An angle value is not a valid enable value and vice versa
    CHECK_STR(request(kb, 1, "5:3:40"), "gesture 5 3 invalid -1\n");
    CHECK_STR(request(kb, 1, "5:2:1"), "gesture 5 2 invalid -1\n");
    CHECK_INT(fake_prop[0xB7], 40);
}

static void test_rejected_write_reports_write_failed_and_actual_value(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_set_error[0xB7] = -2;
    CHECK_STR(request(kb, 1, "8:0:60"), "gesture 8 0 write-failed 40\n");
    CHECK_INT(fake_prop[0xB7], 40);
}

static void test_write_not_applied_by_device_reports_write_failed(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_set_ignored[0xBE] = 1;
    CHECK_STR(request(kb, 1, "8:7:0"), "gesture 8 7 write-failed 1\n");
}

static void test_write_with_failed_readback_reports_read_failed(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_get_error[0xBA] = -1;
    CHECK_STR(request(kb, 1, "8:6:50"), "gesture 8 6 read-failed -1\n");
}

static void test_failed_write_and_failed_readback_reports_write_failed(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    fake_set_error[0xBA] = -1;
    fake_get_error[0xBA] = -1;
    CHECK_STR(request(kb, 1, "8:6:50"), "gesture 8 6 write-failed -1\n");
}

// ---------------------------------------------------------------------------
// cmd_gesture_bragi: device checks
// ---------------------------------------------------------------------------

static void test_other_devices_are_unsupported_without_io(void){
    reset_fakes();
    usbdevice* m55 = make_device(1, P_M55_RGB_PRO, NULL);
    CHECK_STR(request(m55, 1, "2:0"), "gesture 2 0 unsupported -1\n");
    CHECK_INT(io_count, 0);
    CHECK_STR(request(m55, 1, "2:0:40"), "gesture 2 0 unsupported -1\n");
    CHECK_INT(io_count, 0);

    usbdevice* nxp = make_device(2, P_DARKSTAR, NULL);
    nxp->protocol = PROTO_NXP;
    CHECK_STR(request(nxp, 1, "2:0"), "gesture 2 0 unsupported -1\n");
    CHECK_INT(io_count, 0);
}

static void test_receiver_itself_is_unsupported(void){
    reset_fakes();
    usbdevice* dongle = make_device(1, P_DARKSTAR_W, NULL);
    CHECK_STR(request(dongle, 1, "2:1:0"), "gesture 2 1 unsupported -1\n");
    CHECK_INT(io_count, 0);
}

static void test_slipstream_child_is_addressed_directly(void){
    reset_fakes();
    usbdevice* dongle = make_device(1, P_DARKSTAR_W, NULL);
    // The paired mouse reports the wired product id over Slipstream
    usbdevice* child = make_device(2, P_DARKSTAR, dongle);
    CHECK_STR(request(child, 1, "11:2:50"), "gesture 11 2 ok 50\n");
    CHECK_INT(io_count, 2);
    CHECK(io_log[0].kb == child);
    CHECK(io_log[1].kb == child);

    // A child that reports the receiver's product id is still a mouse
    usbdevice* child_w = make_device(3, P_DARKSTAR_W, dongle);
    CHECK_STR(request(child_w, 1, "12:2"), "gesture 12 2 ok 50\n");
}

static void test_inactive_device_reports_inactive_without_io(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    kb->active = 0;
    CHECK_STR(request(kb, 1, "4:0:30"), "gesture 4 0 inactive -1\n");
    CHECK_INT(io_count, 0);

    kb->active = 1;
    kb->needs_fw_update = true;
    kb->features = FEAT_FWUPDATE | FEAT_FWVERSION;
    CHECK_STR(request(kb, 1, "4:0"), "gesture 4 0 inactive -1\n");
    CHECK_INT(io_count, 0);
}

// ---------------------------------------------------------------------------
// cmd_gesture_bragi: malformed requests are ignored
// ---------------------------------------------------------------------------

static void test_malformed_requests_are_ignored(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    static const char* bad[] = {
        "", ":", ":0", "abc:0", "12", "12:", "12:8", "12:9", "12:a", "12:-1",
        "12:0x", "12:00", "12:01", "12;0", "-1:0", " 12:0", "12345678901:0",
    };
    for(size_t i = 0; i < sizeof(bad) / sizeof(*bad); i++){
        request(kb, 1, bad[i]);
        if(notify_calls || io_count)
            fprintf(stderr, "  request \"%s\" was not ignored\n", bad[i]);
        CHECK_INT(notify_calls, 0);
        CHECK_INT(io_count, 0);
    }
}

static void test_invalid_notify_node_is_ignored(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    request(kb, -1, "1:0");
    CHECK_INT(notify_calls, 0);
    request(kb, OUTFIFO_MAX, "1:0");
    CHECK_INT(notify_calls, 0);
    CHECK_INT(io_count, 0);
}

// ---------------------------------------------------------------------------
// cmd_gesture_bragi: locking
// ---------------------------------------------------------------------------

static void test_usb_io_runs_outside_the_input_lock(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    request(kb, 1, "1:0:50");
    CHECK_INT(io_count, 2);
    for(int i = 0; i < io_count; i++)
        CHECK_INT(io_log[i].imutex_held, 0);
    // The reply itself is written under the input lock, which is then released
    CHECK_INT(nprintf_imutex_held, 1);
    CHECK(!any_imutex_held());
}

// ---------------------------------------------------------------------------
// Activation: never reads or writes gesture settings
// ---------------------------------------------------------------------------

static void test_software_mode_keeps_disabled_gestures_disabled(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    kb->active = 0;
    // The user disabled backward and right
    fake_prop[0xBC] = 0;
    fake_prop[0xBE] = 0;
    io_count = 0;
    CHECK_INT(setactive_bragi(kb, BRAGI_MODE_SOFTWARE), 0);
    CHECK(!wrote_gesture_property());
    CHECK_INT(fake_prop[0xBC], 0);
    CHECK_INT(fake_prop[0xBE], 0);
    CHECK_INT(fake_prop[0xBB], 1);
    // Only the mode switch is written, and nothing is read
    CHECK_INT(count_io('s'), 1);
    CHECK_INT(io_log[0].prop, BRAGI_MODE);
    CHECK_INT(io_log[0].value, BRAGI_MODE_SOFTWARE);
    CHECK_INT(count_io('g'), 0);
}

static void test_software_mode_on_child_does_not_touch_gestures(void){
    reset_fakes();
    usbdevice* dongle = make_device(1, P_DARKSTAR_W, NULL);
    usbdevice* child = make_device(2, P_DARKSTAR, dongle);
    io_count = 0;
    CHECK_INT(setactive_bragi(child, BRAGI_MODE_SOFTWARE), 0);
    CHECK(!wrote_gesture_property());
    CHECK_INT(count_io('g'), 0);
}

static void test_receiver_activation_does_not_touch_gestures(void){
    reset_fakes();
    usbdevice* dongle = make_device(1, P_DARKSTAR_W, NULL);
    io_count = 0;
    CHECK_INT(setactive_bragi(dongle, BRAGI_MODE_SOFTWARE), 0);
    CHECK_INT(count_io('g'), 0);
    CHECK(!wrote_gesture_property());
}

static void test_hardware_mode_and_other_devices_do_not_touch_gestures(void){
    reset_fakes();
    usbdevice* kb = make_device(1, P_DARKSTAR, NULL);
    io_count = 0;
    CHECK_INT(setactive_bragi(kb, BRAGI_MODE_HARDWARE), 0);
    CHECK_INT(count_io('g'), 0);
    CHECK(!wrote_gesture_property());

    usbdevice* m55 = make_device(2, P_M55_RGB_PRO, NULL);
    io_count = 0;
    CHECK_INT(setactive_bragi(m55, BRAGI_MODE_SOFTWARE), 0);
    CHECK_INT(count_io('g'), 0);
    CHECK(!wrote_gesture_property());
}

static void test_idle_wireless_darkstar_is_not_polled(void){
    usbdevice receiver = {0}, mouse = {0};
    mouse.vendor = V_CORSAIR;
    mouse.product = P_DARKSTAR_W;
    mouse.parent = &receiver;
    const int64_t start = 1000000;
    // No input yet: counted from when polling began
    fake_last_input_ms = 0;
    CHECK(!darkstar_poll_paused(&mouse, start + DARKSTAR_POLL_IDLE_MS - 1, start));
    CHECK(darkstar_poll_paused(&mouse, start + DARKSTAR_POLL_IDLE_MS, start));
    // Input resumes polling; 10 minutes after the last input it pauses again
    fake_last_input_ms = start + 5 * 60 * 1000;
    CHECK(!darkstar_poll_paused(&mouse, start + DARKSTAR_POLL_IDLE_MS, start));
    CHECK(!darkstar_poll_paused(&mouse, fake_last_input_ms + DARKSTAR_POLL_IDLE_MS - 1, start));
    CHECK(darkstar_poll_paused(&mouse, fake_last_input_ms + DARKSTAR_POLL_IDLE_MS, start));
    CHECK(DARKSTAR_POLL_IDLE_MS == 10 * 60 * 1000);
}

static void test_wired_darkstar_and_other_devices_are_always_polled(void){
    usbdevice receiver = {0}, wired = {0}, other = {0};
    wired.vendor = V_CORSAIR;
    wired.product = P_DARKSTAR;
    other.vendor = V_CORSAIR;
    other.product = P_GENERIC_BRAGI_DONGLE;
    other.parent = &receiver;
    fake_last_input_ms = 0;
    const int64_t late = (int64_t)365 * 24 * 60 * 60 * 1000;
    CHECK(!darkstar_poll_paused(&wired, late, 0));
    CHECK(!darkstar_poll_paused(&other, late, 0));
}

int main(void){
    test_after_each = check_fakes_after_test;
    RUN_TEST(test_read_maps_each_field_to_its_property);
    RUN_TEST(test_reply_goes_to_requested_notify_node);
    RUN_TEST(test_request_id_is_echoed_exactly);
    RUN_TEST(test_read_failure_reports_read_failed);
    RUN_TEST(test_angle_is_reported_as_stored_even_outside_the_range);
    RUN_TEST(test_out_of_range_enable_value_is_not_reported);
    RUN_TEST(test_every_valid_angle_is_written_and_confirmed);
    RUN_TEST(test_enable_writes_both_states);
    RUN_TEST(test_write_changes_only_the_selected_property);
    RUN_TEST(test_invalid_values_are_rejected_without_io);
    RUN_TEST(test_rejected_write_reports_write_failed_and_actual_value);
    RUN_TEST(test_write_not_applied_by_device_reports_write_failed);
    RUN_TEST(test_write_with_failed_readback_reports_read_failed);
    RUN_TEST(test_failed_write_and_failed_readback_reports_write_failed);
    RUN_TEST(test_other_devices_are_unsupported_without_io);
    RUN_TEST(test_receiver_itself_is_unsupported);
    RUN_TEST(test_slipstream_child_is_addressed_directly);
    RUN_TEST(test_inactive_device_reports_inactive_without_io);
    RUN_TEST(test_malformed_requests_are_ignored);
    RUN_TEST(test_invalid_notify_node_is_ignored);
    RUN_TEST(test_usb_io_runs_outside_the_input_lock);
    RUN_TEST(test_software_mode_keeps_disabled_gestures_disabled);
    RUN_TEST(test_software_mode_on_child_does_not_touch_gestures);
    RUN_TEST(test_receiver_activation_does_not_touch_gestures);
    RUN_TEST(test_hardware_mode_and_other_devices_do_not_touch_gestures);
    RUN_TEST(test_idle_wireless_darkstar_is_not_polled);
    RUN_TEST(test_wired_darkstar_and_other_devices_are_always_polled);
    return TEST_SUMMARY();
}
