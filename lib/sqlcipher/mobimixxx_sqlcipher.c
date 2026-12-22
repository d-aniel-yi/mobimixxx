/*
 * mobimixxx: SQLCipher, to read and write the OneLibrary database of a stick
 * (PIONEER/rekordbox/exportLibrary.db).
 *
 * The amalgamation (sqlite3.c, SQLCipher 4.6.1) is compiled here under names of
 * its own (sqlcipher_names.h), so it does not clash with the SQLite that Mixxx
 * and Qt use.
 *
 * Crypto: OpenSSL on Linux, CommonCrypto on macOS (both SQLCipher's own), and
 * on Windows the provider below, made from Windows' own BCrypt, so the build
 * needs no extra library there.
 */

#include "sqlcipher_names.h"
#include "sqlite3.c"

#ifdef SQLCIPHER_CRYPTO_MOBIMIXXX

#include <windows.h>
#include <bcrypt.h>

#ifndef NT_SUCCESS
#define NT_SUCCESS(status) (((NTSTATUS)(status)) >= 0)
#endif

static LPCWSTR mobimixxx_hash_name(int algorithm) {
  switch(algorithm) {
    case SQLCIPHER_HMAC_SHA1: return BCRYPT_SHA1_ALGORITHM;
    case SQLCIPHER_HMAC_SHA256: return BCRYPT_SHA256_ALGORITHM;
    case SQLCIPHER_HMAC_SHA512: return BCRYPT_SHA512_ALGORITHM;
    default: return NULL;
  }
}

static int mobimixxx_activate(void *ctx) { return SQLITE_OK; }
static int mobimixxx_deactivate(void *ctx) { return SQLITE_OK; }
static const char* mobimixxx_get_provider_name(void *ctx) { return "bcrypt"; }
static const char* mobimixxx_get_provider_version(void *ctx) { return "windows"; }
static int mobimixxx_add_random(void *ctx, void *buffer, int length) { return SQLITE_OK; }

static int mobimixxx_random(void *ctx, void *buffer, int length) {
  return NT_SUCCESS(BCryptGenRandom(NULL, (PUCHAR)buffer, (ULONG)length,
             BCRYPT_USE_SYSTEM_PREFERRED_RNG)) ? SQLITE_OK : SQLITE_ERROR;
}

static int mobimixxx_hmac(void *ctx, int algorithm, unsigned char *hmac_key, int key_sz,
    unsigned char *in, int in_sz, unsigned char *in2, int in2_sz, unsigned char *out) {
  BCRYPT_ALG_HANDLE alg = NULL;
  BCRYPT_HASH_HANDLE hash = NULL;
  DWORD hash_sz = 0, got = 0;
  int rc = SQLITE_ERROR;
  LPCWSTR name = mobimixxx_hash_name(algorithm);
  if(name == NULL || in == NULL) return SQLITE_ERROR;
  if(!NT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, name, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG))) goto done;
  if(!NT_SUCCESS(BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hash_sz, sizeof(hash_sz), &got, 0))) goto done;
  if(!NT_SUCCESS(BCryptCreateHash(alg, &hash, NULL, 0, hmac_key, (ULONG)key_sz, 0))) goto done;
  if(!NT_SUCCESS(BCryptHashData(hash, in, (ULONG)in_sz, 0))) goto done;
  if(in2 != NULL && !NT_SUCCESS(BCryptHashData(hash, in2, (ULONG)in2_sz, 0))) goto done;
  if(!NT_SUCCESS(BCryptFinishHash(hash, out, hash_sz, 0))) goto done;
  rc = SQLITE_OK;
done:
  if(hash) BCryptDestroyHash(hash);
  if(alg) BCryptCloseAlgorithmProvider(alg, 0);
  return rc;
}

static int mobimixxx_kdf(void *ctx, int algorithm, const unsigned char *pass, int pass_sz,
    unsigned char* salt, int salt_sz, int workfactor, int key_sz, unsigned char *key) {
  BCRYPT_ALG_HANDLE alg = NULL;
  int rc = SQLITE_ERROR;
  LPCWSTR name = mobimixxx_hash_name(algorithm);
  if(name == NULL) return SQLITE_ERROR;
  if(!NT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, name, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG))) goto done;
  if(!NT_SUCCESS(BCryptDeriveKeyPBKDF2(alg, (PUCHAR)pass, (ULONG)pass_sz, salt, (ULONG)salt_sz,
         (ULONGLONG)workfactor, key, (ULONG)key_sz, 0))) goto done;
  rc = SQLITE_OK;
done:
  if(alg) BCryptCloseAlgorithmProvider(alg, 0);
  return rc;
}

/* AES-256-CBC without padding, as SQLCipher's other providers */
static int mobimixxx_cipher(void *ctx, int mode, unsigned char *key, int key_sz,
    unsigned char *iv, unsigned char *in, int in_sz, unsigned char *out) {
  BCRYPT_ALG_HANDLE alg = NULL;
  BCRYPT_KEY_HANDLE handle = NULL;
  unsigned char chain[16];
  ULONG done_sz = 0;
  int rc = SQLITE_ERROR;
  NTSTATUS status;
  /* BCrypt changes the IV it is given */
  memcpy(chain, iv, sizeof(chain));
  if(!NT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, NULL, 0))) goto done;
  if(!NT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC,
         sizeof(BCRYPT_CHAIN_MODE_CBC), 0))) goto done;
  if(!NT_SUCCESS(BCryptGenerateSymmetricKey(alg, &handle, NULL, 0, key, (ULONG)key_sz, 0))) goto done;
  if(mode == CIPHER_ENCRYPT) {
    status = BCryptEncrypt(handle, in, (ULONG)in_sz, NULL, chain, sizeof(chain), out, (ULONG)in_sz, &done_sz, 0);
  } else {
    status = BCryptDecrypt(handle, in, (ULONG)in_sz, NULL, chain, sizeof(chain), out, (ULONG)in_sz, &done_sz, 0);
  }
  if(!NT_SUCCESS(status) || done_sz != (ULONG)in_sz) goto done;
  rc = SQLITE_OK;
done:
  if(handle) BCryptDestroyKey(handle);
  if(alg) BCryptCloseAlgorithmProvider(alg, 0);
  return rc;
}

static const char* mobimixxx_get_cipher(void *ctx) { return "aes-256-cbc"; }
static int mobimixxx_get_key_sz(void *ctx) { return 32; }
static int mobimixxx_get_iv_sz(void *ctx) { return 16; }
static int mobimixxx_get_block_sz(void *ctx) { return 16; }

static int mobimixxx_get_hmac_sz(void *ctx, int algorithm) {
  switch(algorithm) {
    case SQLCIPHER_HMAC_SHA1: return 20;
    case SQLCIPHER_HMAC_SHA256: return 32;
    case SQLCIPHER_HMAC_SHA512: return 64;
    default: return 0;
  }
}

static int mobimixxx_ctx_init(void **ctx) { return SQLITE_OK; }
static int mobimixxx_ctx_free(void **ctx) { return SQLITE_OK; }
static int mobimixxx_fips_status(void *ctx) { return 0; }

int sqlcipher_mobimixxx_setup(sqlcipher_provider *p) {
  p->activate = mobimixxx_activate;
  p->deactivate = mobimixxx_deactivate;
  p->get_provider_name = mobimixxx_get_provider_name;
  p->random = mobimixxx_random;
  p->hmac = mobimixxx_hmac;
  p->kdf = mobimixxx_kdf;
  p->cipher = mobimixxx_cipher;
  p->get_cipher = mobimixxx_get_cipher;
  p->get_key_sz = mobimixxx_get_key_sz;
  p->get_iv_sz = mobimixxx_get_iv_sz;
  p->get_block_sz = mobimixxx_get_block_sz;
  p->get_hmac_sz = mobimixxx_get_hmac_sz;
  p->ctx_init = mobimixxx_ctx_init;
  p->ctx_free = mobimixxx_ctx_free;
  p->add_random = mobimixxx_add_random;
  p->fips_status = mobimixxx_fips_status;
  p->get_provider_version = mobimixxx_get_provider_version;
  return SQLITE_OK;
}

#endif /* SQLCIPHER_CRYPTO_MOBIMIXXX */
