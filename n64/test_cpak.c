/* Controller Pak checks as a ROM without the game:
 *   make -C n64 test_cpak.z64
 *   timeout 60 <ares> n64/test_cpak.z64 > out.txt 2>&1
 *
 * Detects the accessory in port 1, validates (formatting if needed) the Controller Pak,
 * writes one 32-block note (8,192 bytes, the size of one PSX memory card block), reads it
 * back byte for byte, checks the free space, and deletes it again. Also checks whether
 * libdragon's write_mempak_entry_data keeps custom vendor/game_id values. */
#include <libdragon.h>
#include <string.h>

enum { NOTE_BLOCKS = 32, NOTE_BYTES = NOTE_BLOCKS * MEMPAK_BLOCK_SIZE };

static uint8_t tx_buf[NOTE_BYTES];
static uint8_t rx_buf[NOTE_BYTES];

static const char *accessory_name(joypad_accessory_type_t type)
{
    switch (type) {
    case JOYPAD_ACCESSORY_TYPE_NONE:           return "none";
    case JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK: return "Controller Pak";
    case JOYPAD_ACCESSORY_TYPE_RUMBLE_PAK:     return "Rumble Pak";
    case JOYPAD_ACCESSORY_TYPE_TRANSFER_PAK:   return "Transfer Pak";
    case JOYPAD_ACCESSORY_TYPE_BIO_SENSOR:     return "Bio Sensor";
    case JOYPAD_ACCESSORY_TYPE_SNAP_STATION:   return "Snap Station";
    default:                                   return "unknown";
    }
}

static uint32_t pattern_byte(unsigned i)
{
    uint32_t x = i * 2654435761u ^ 0x5A3C9E17u;
    return (x >> 24) & 0xFFu;
}

static int run_checks(void)
{
    int port = JOYPAD_PORT_1;
    joypad_accessory_type_t acc = JOYPAD_ACCESSORY_TYPE_UNKNOWN;
    uint32_t start = get_ticks_ms();
    int err, free_before, free_after, free_end, i, bad = 0;
    entry_structure_t w_entry, r_entry;
    int found = -1;

    /* Accessory detection runs asynchronously on Joybus; wait up to 2 s for it to settle. */
    while ((uint32_t)(get_ticks_ms() - start) < 2000) {
        joypad_poll();
        acc = joypad_get_accessory_type(port);
        if (acc != JOYPAD_ACCESSORY_TYPE_UNKNOWN && acc != JOYPAD_ACCESSORY_TYPE_NONE)
            break;
        wait_ms(20);
    }
    debugf("cpak: port 1 connected=%d accessory=%s (%d)\n",
           joypad_is_connected(port), accessory_name(acc), (int)acc);
    if (acc != JOYPAD_ACCESSORY_TYPE_CONTROLLER_PAK) {
        debugf("cpak: FAIL: no Controller Pak detected in port 1\n");
        return 1;
    }

    err = validate_mempak(port);
    debugf("cpak: validate_mempak -> %d\n", err);
    if (err == -3) {
        debugf("cpak: unformatted or invalid, calling format_mempak\n");
        err = format_mempak(port);
        debugf("cpak: format_mempak -> %d\n", err);
        if (err) {
            debugf("cpak: FAIL: format_mempak failed (%d)\n", err);
            return 1;
        }
        err = validate_mempak(port);
        debugf("cpak: validate_mempak (after format) -> %d\n", err);
    }
    if (err) {
        debugf("cpak: FAIL: validate_mempak failed (%d)\n", err);
        return 1;
    }

    free_before = get_mempak_free_space(port);
    debugf("cpak: free space before write: %d blocks (%d bytes)\n",
           free_before, free_before * MEMPAK_BLOCK_SIZE);
    for (i = 0; i < 16; i++) {
        memset(&r_entry, 0, sizeof r_entry);
        if (get_mempak_entry(port, i, &r_entry) == 0 && r_entry.valid)
            debugf("cpak: existing entry %d: name=\"%s\" blocks=%u vendor=%06lX game_id=%04X region=%02X\n",
                   i, r_entry.name, (unsigned)r_entry.blocks,
                   (unsigned long)r_entry.vendor, (unsigned)r_entry.game_id, (unsigned)r_entry.region);
    }
    if (free_before < NOTE_BLOCKS) {
        debugf("cpak: FAIL: need %d free blocks, have %d\n", NOTE_BLOCKS, free_before);
        return 1;
    }

    for (i = 0; i < NOTE_BYTES; i++)
        tx_buf[i] = (uint8_t)pattern_byte((unsigned)i);
    memset(&w_entry, 0, sizeof w_entry);
    w_entry.vendor = 0x523634; /* "R64" — expected to be overwritten by libdragon */
    w_entry.game_id = 0x5257;  /* "RW"  — expected to be overwritten by libdragon */
    w_entry.region = 0x45;     /* 'E' (USA) */
    w_entry.blocks = NOTE_BLOCKS;
    strlcpy(w_entry.name, "CPAKTEST.A", sizeof w_entry.name);

    err = write_mempak_entry_data(port, &w_entry, tx_buf);
    debugf("cpak: write_mempak_entry_data (%d blocks) -> %d (entry_id=%u inode=%u)\n",
           NOTE_BLOCKS, err, (unsigned)w_entry.entry_id, (unsigned)w_entry.inode);
    if (err) {
        debugf("cpak: FAIL: write_mempak_entry_data failed (%d)\n", err);
        return 1;
    }

    free_after = get_mempak_free_space(port);
    debugf("cpak: free space after write: %d blocks (delta %d)\n",
           free_after, free_after - free_before);
    if (free_after != free_before - NOTE_BLOCKS) {
        debugf("cpak: FAIL: expected %d free blocks after write\n", free_before - NOTE_BLOCKS);
        bad++;
    }

    for (i = 0; i < 16; i++) {
        memset(&r_entry, 0, sizeof r_entry);
        if (get_mempak_entry(port, i, &r_entry) == 0 && r_entry.valid &&
            strncmp(r_entry.name, "CPAKTEST", 8) == 0) {
            found = i;
            break;
        }
    }
    if (found < 0) {
        debugf("cpak: FAIL: written entry not found in directory\n");
        return 1;
    }
    debugf("cpak: read entry %d: name=\"%s\" blocks=%u vendor=%06lX game_id=%04X region=%02X inode=%u\n",
           found, r_entry.name, (unsigned)r_entry.blocks,
           (unsigned long)r_entry.vendor, (unsigned)r_entry.game_id, (unsigned)r_entry.region, (unsigned)r_entry.inode);
    if (r_entry.vendor != 0x523634 || r_entry.game_id != 0x5257)
        debugf("cpak: note: libdragon replaced vendor/game_id (stored %06lX/%04X)\n",
               (unsigned long)r_entry.vendor, (unsigned)r_entry.game_id);

    memset(rx_buf, 0, sizeof rx_buf);
    err = read_mempak_entry_data(port, &r_entry, rx_buf);
    debugf("cpak: read_mempak_entry_data -> %d\n", err);
    if (err) {
        debugf("cpak: FAIL: read_mempak_entry_data failed (%d)\n", err);
        return 1;
    }

    for (i = 0; i < NOTE_BYTES; i++) {
        if (rx_buf[i] != tx_buf[i]) {
            if (bad < 10)
                debugf("cpak: mismatch at byte %d: got %02X want %02X\n", i, rx_buf[i], tx_buf[i]);
            bad++;
        }
    }
    debugf("cpak: verified %d bytes, %d wrong\n", NOTE_BYTES, bad);

    err = delete_mempak_entry(port, &r_entry);
    debugf("cpak: delete_mempak_entry -> %d\n", err);
    if (err) {
        debugf("cpak: FAIL: delete_mempak_entry failed (%d)\n", err);
        return 1;
    }

    free_end = get_mempak_free_space(port);
    debugf("cpak: free space after delete: %d blocks (restored=%d)\n",
           free_end, free_end == free_before);
    if (free_end != free_before) {
        debugf("cpak: FAIL: free space not restored (%d != %d)\n", free_end, free_before);
        bad++;
    }

    debugf("cpak: %s\n", bad ? "FAIL" : "all checks passed");
    return bad ? 1 : 0;
}

int main(void)
{
    debug_init_isviewer();
    joypad_init();
    timer_init();
    run_checks();
    for (;;) {}
}
