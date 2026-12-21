# T-Store — GitHub files and folders straight to microSD

I've been working on **T-Store** for the **T-Embed CC1101 Plus**, based on Bruce 1.17.

Connect to Wi-Fi, search GitHub (or search by a username/organization), open a repo and choose the file or folder you want on your microSD. You don't need a token or the whole repository.

• Browse folders with the encoder and choose the SD destination.
• Copy any file type as data. Existing files are kept; nothing is automatically run or flashed.
• Native streaming, progress, cancellation, saved copy jobs, resume and integrity checks.
• Includes the PSRAM fix for the TLS memory-allocation error.

**Why a firmware fork instead of a JS app?**
The interface is still JS. Stock Bruce's JS HTTP API buffers responses in memory and doesn't expose the streaming/resume/cancellation controls this needs. The fork adds the native download bridge; the UI is bundled into the firmware. A smaller JS-only version for stock Bruce is also in the repo.

**Build note:** this is a custom build, not an official release. The native BIN is 57,104 bytes over the stock app slot, so it needs a verified larger existing slot. Don't flash it into a stock-size slot. The web flasher is experimental and checks the actual slot; USB flashing still needs hardware testing.

**Source, downloads & setup:** https://github.com/denagiu54/T-Store
**Web-flasher source and setup:** https://github.com/denagiu54/T-Store/tree/main/docs

Questions, ideas or problems with T-Store? Leave a comment here or open an issue: https://github.com/denagiu54/T-Store/issues
