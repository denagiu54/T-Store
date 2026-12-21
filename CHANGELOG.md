# Changes

## Owner search and all-file copying

- Added **Search by owner** to native Bruce and the other firmware. Usernames and organizations work, with optional `@`, paginated results and forks included.
- Removed extension allowlists from direct GitHub copying. Binaries, archives, source, scripts and extensionless files remain data; T-Store does not run or flash them.
- Kept path validation, metadata protection, existing-file preservation and the native Bruce PSRAM TLS fix.
- Published native Bruce source, build metadata and the diagnostic app image. Its stock-slot overflow remains clearly marked.
- Rebuilt the other firmware with ESP-IDF 5.4.1; 213 backend assertions pass. Earlier local images were preserved.
- Added the experimental app-only web flasher, build manifests, source snapshot, issue templates and clearer version/build documentation.
- Explained why the full Bruce download engine requires firmware APIs even though its interface remains JavaScript.
