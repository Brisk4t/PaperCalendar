// Google sign-in and Calendar API client. Needs Wi-Fi; also sets the clock from Google's replies.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    GOOGLE_OK,
    GOOGLE_NO_NETWORK,
    GOOGLE_SIGNED_OUT, // access was revoked or expired: sign in again
    GOOGLE_ERROR,
} google_result_t;

// Sign-in, step 1: the address to open in a browser
void google_auth_url(char *out, size_t size);
// Step 2: takes the address the browser ended up on and saves the account.
// On failure, error holds a message for the user.
bool google_finish_sign_in(const char *url, char *error, size_t error_size);

// Gets access tokens for all accounts. GOOGLE_OK if at least one can be used.
google_result_t google_login(void);
// Fills cal_store from all usable accounts. GOOGLE_SIGNED_OUT: complete except for accounts
// that need signing in again. Any other failure: cal_store is incomplete.
google_result_t google_fetch(int32_t from_day, int32_t to_day);
void google_remove_account(int index);
