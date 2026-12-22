# SQLCipher for mobimixxx

[SQLCipher](https://github.com/sqlcipher/sqlcipher) 4.6.1 (BSD-style, see
LICENSE.md; SQLite itself is in the public domain), to open the OneLibrary
database of a rekordbox stick (`PIONEER/rekordbox/exportLibrary.db`).

- `sqlite3.c`, `sqlite3.h`: the amalgamation, made from tag v4.6.1 with
  `./configure --enable-tempstore=yes CFLAGS="-DSQLITE_HAS_CODEC" && make sqlite3.c`,
  then patched in two places (marked `mobimixxx`) so that a crypto provider
  of our own (`SQLCIPHER_CRYPTO_MOBIMIXXX`) can be chosen.
- `sqlcipher_names.h`: every public `sqlite3_*` name, renamed to
  `mobi_cipher_*`, so this copy does not clash with the SQLite of Mixxx and
  Qt. Made from `sqlite3.h` and `sqlite3.c`.
- `mobimixxx_sqlcipher.c`: compiles the above, and on Windows adds the crypto
  provider made from BCrypt. Linux uses OpenSSL, macOS CommonCrypto.

Use it from C++ through `src/library/rekordbox/onelibrary.*`, never by
including `sqlite3.h` directly without `sqlcipher_names.h` first.
