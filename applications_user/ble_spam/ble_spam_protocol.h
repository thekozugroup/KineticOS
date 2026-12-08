#pragma once

#include <stdint.h>

#include "ble_spam.h"

/* Advertisement payloads the BLE Spam app floods. Each builder fills `out`
 * with a complete advertisement packet (a sequence of [len][type][payload]
 * records) and returns the byte count, or 0 when the packet does not fit the
 * 31-byte advertising buffer.
 *
 * The builders are clean-room: the byte sequences were written from public
 * protocol notes (Apple Continuity, Google Fast Pair, Samsung EasySetup,
 * Windows Swift Pair, Typo LoveSpouse), not copied from any firmware's
 * sources. The advertising names are all KineticOS-branded. */

/* Apple: advertise a Continuity record so iPhones and iPads show a popup.
 * type picks the record; 0 means "pick a common one at random". */
uint8_t ble_spam_packet_apple(uint8_t* out, uint8_t out_size, uint8_t type, uint32_t seed);

/* Google Fast Pair: a service data record carrying a 24-bit model id.
 * model 0 means "pick a known id at random". */
uint8_t ble_spam_packet_fastpair(uint8_t* out, uint8_t out_size, uint32_t model, uint32_t seed);

/* Samsung EasySetup: a manufacturer record for buds or a watch.
 * buds 1/0 picks the record; model 0 picks a known id at random. */
uint8_t ble_spam_packet_samsung(
    uint8_t* out,
    uint8_t out_size,
    bool buds,
    uint32_t model,
    uint32_t seed);

/* Windows Swift Pair: a manufacturer record with the name as the payload.
 * name is copied verbatim; pass "" to use the fallback name. */
uint8_t ble_spam_packet_swiftpair(uint8_t* out, uint8_t out_size, const char* name);

/* Typo LoveSpouse: control codes for the LoveSpouse toys. */
uint8_t ble_spam_packet_lovespouse(uint8_t* out, uint8_t out_size, bool play, uint32_t seed);

/* Human Interface Device profile: makes the device show up as a peripheral
 * in the Bluetooth device lists. */
uint8_t ble_spam_packet_hid(uint8_t* out, uint8_t out_size, const char* name);

/* Rotating-name flood: the flags + complete-local-name structure only. */
uint8_t ble_spam_packet_name(uint8_t* out, uint8_t out_size, const char* name);

/* A short, stable pseudo-random number derived from `seed` and `salt`.
 * Used for random ids, colors and battery levels in the flooded records. */
uint32_t ble_spam_rand(uint32_t seed, uint32_t salt);