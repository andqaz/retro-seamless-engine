# Profiles, LAN and recovery

## Save and share

Changes are stored per game. Storage takes a short lock, checks the document version and replaces the saved file on the same volume. Use Settings → Profile backups before major changes. A settings backup does not include game saves.

A .rseprofile is a constrained ZIP containing settings and optional cover and banner artwork. The reader checks archive structure and checksums, rejects nested paths and limits metadata to 512 KiB and each image to 12 MiB. Use Export profile rather than renaming an arbitrary ZIP. The recipient supplies their installation. Check that you can share any artwork.

## Network play

Select the correct interface when Wi-Fi, Ethernet or virtual adapters coexist. The local Winsock check sends packets to this PC. A pass establishes only local operation. Test discovery with a second PC on the LAN and matching game versions. Internet play still depends on the game’s servers, routing and publisher support. Avoid modified clients on protected servers. The adapter can restore network fields while retaining unrelated game settings.

## Troubleshooting

| Symptom | First check |
|---|---|
| Audio with a black screen | Launch the original. Try a supported windowed mode and turn off competing overlays. |
| Play remains unavailable | Wait for Steam and any child game process to exit. Inspect the task list before a second launch. |
| Only a small split-view difference | Both sides can share earlier rendering stages. Use two independent launches. |
| Missing enhancement | Check renderer, installation and preparation report. A skipped file is left alone. |
| No matching profile | Relink the local executable. Do not import over the only saved configuration without a backup. |
| Restore failed | Close the game and check write access. Keep the original and backup until verified. |

Export diagnostics from the game card. Review paths and personal data before posting a report.

[Storage](../../compat/launcher/profile_store.cpp) · [Archive](../../compat/launcher/profile_archive.cpp) · [LAN](../../compat/launcher/network.cpp)
