# Catalog reader attribution

The RPF9 header, cipher, record and bounded reader implementations in src/rpf9 are adapted from nineforge0/forge9, revision4381033b41de3bcddb2ef2c267ceaa14a5ccf5e6, MIT. The complete license is LICENSE.forge9.

ProjectMandy adds mixed normal/compact directory reconstruction, strict completeness checks, local executable input discovery and preparation reporting. No recovered hash dictionaries, catalogs, cipher tables, keys or game fixtures are included.

The typed PSO and self-describing metadata readers in src/pso.rs and src/meta7a.rs are adapted from holdmysocks/SixNG revision ba3b9baa8ec77f3b08d9298f1b41e3992f925d48 under GPL-3.0 (LICENSE.sixng). They retain numeric schema identities but omit the donor's recovered field/struct/enum name tables and external dictionaries. Values come only from the local installation. The combined metadata-reader executable is GPL-3.0-only.
