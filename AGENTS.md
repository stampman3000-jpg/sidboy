Global rules: also follow ~/agents/AGENTS.md

# Sidboy

Sidboy is an original MPC VST2 instrument. Keep its UID and parameter order stable.
The C engine drives a single SID through the C ABI in src/chip.h. Keep the audio
path free of allocation, locking, logging and file access. Both SID libraries
retain their upstream notices. Keep the CPU benchmark and factory presets runnable.
Build against MPC Plugin Builder SDK 1.2. Preserve the 32 Factory XPLs in
their released order and keep their indices below converted packs. The legacy
JSON reader is used by the offline converter and tests. Keep the plugin's
startup sound and full-state recall compatible with earlier releases.

Use original patches and artwork. Keep firmware, board emulation, ROM loaders,
firmware-derived data and branding from other instruments out of this repo.
Use only the official SDK and Johnny's OP3000 shell as MPC references.

Build and test locally. Get approval before connecting to the MPC or publishing.
