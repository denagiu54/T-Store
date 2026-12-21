/* T-Store for Bruce 1.17. No downloaded script is ever loaded or executed. */
function createTStore(api) {
    var wifi = api.wifi;
    var storage = api.storage;
    var dialog = api.dialog;
    var keyboard = api.keyboard;
    var display = api.display;
    var ROOT = "/apps_data/tstore-bruce";
    var FILE_LIMIT = 98304;
    var JSON_LIMIT = 65536;
    var NODE_LIMIT = 256;
    var PLAN_LIMIT = 64;
    var PAGE_SIZE = 5;
    var state = { destination: "/Downloads/T-Store", offline: false, recent: [] };

    function fail(message) { throw new Error(message); }
    function sd(path) { return { fs: "sd", path: path }; }
    function integer(n) { return typeof n === "number" && n >= 0 && n === Math.floor(n); }
    function asciiWord(c) {
        var n = c.charCodeAt(0);
        return (n >= 48 && n <= 57) || (n >= 65 && n <= 90) || (n >= 97 && n <= 122);
    }
    function safePath(path, absolute) {
        if (typeof path !== "string" || !path || path.length > 190) return false;
        if (absolute) { if (path.charAt(0) !== "/") return false; path = path.substring(1); }
        else if (path.charAt(0) === "/") return false;
        var parts = path.split("/");
        for (var i = 0; i < parts.length; i++) {
            var part = parts[i];
            if (!part || part.length > 80 || part.charAt(0) === "." || part.charAt(0) === " " ||
                part.charAt(part.length - 1) === "." || part.charAt(part.length - 1) === " ") return false;
            for (var j = 0; j < part.length; j++)
                if (!asciiWord(part.charAt(j)) && " ._-()".indexOf(part.charAt(j)) < 0) return false;
        }
        return true;
    }
    function safeDestination(path) {
        var normalized = typeof path === "string" ? path.toLowerCase() : "";
        return safePath(path, true) && path.length <= 100 && normalized !== ROOT &&
            normalized.substring(0, ROOT.length + 1) !== ROOT + "/";
    }
    function safeRepo(repo) {
        if (!safePath(repo, false) || repo.length > 140 || repo.split("/").length !== 2) return false;
        for (var i = 0; i < repo.length; i++)
            if (!asciiWord(repo.charAt(i)) && "/._-".indexOf(repo.charAt(i)) < 0) return false;
        return true;
    }
    function shaId(value) {
        if (typeof value !== "string" || value.length !== 40) return false;
        for (var i = 0; i < value.length; i++) if ("0123456789abcdefABCDEF".indexOf(value.charAt(i)) < 0) return false;
        return true;
    }
    function supported(path) {
        var name = path.substring(path.lastIndexOf("/") + 1).toLowerCase();
        if (name === "license" || name === "copying" || name === "notice" || name === "readme") return true;
        var dot = name.lastIndexOf(".");
        if (dot < 0) return false;
        var ext = name.substring(dot);
        var types = [".js", ".json", ".txt", ".md", ".csv", ".ir", ".sub", ".nfc", ".rfid", ".rtttl", ".mp3", ".wav", ".png", ".jpg", ".jpeg", ".bmp", ".gif"];
        for (var i = 0; i < types.length; i++) if (ext === types[i]) return true;
        return false;
    }
    function encode(value, slash) {
        var out = "";
        var hex = "0123456789ABCDEF";
        for (var i = 0; i < value.length; i++) {
            var c = value.charAt(i);
            var n = value.charCodeAt(i);
            if (n > 127) fail("Use ASCII repository names and search terms.");
            if (asciiWord(c) || "-._~".indexOf(c) >= 0 || (slash && c === "/")) out += c;
            else out += "%" + hex.charAt(n >> 4) + hex.charAt(n & 15);
        }
        return out;
    }
    function parent(path) { var at = path.lastIndexOf("/"); return at <= 0 ? "/" : path.substring(0, at); }
    function basename(path) { return path.substring(path.lastIndexOf("/") + 1); }
    function stat(path) {
        if (path === "/") return { name: "/", isDirectory: true, size: 0 };
        var entries = storage.readdir(sd(parent(path)), { withFileTypes: true });
        var name = basename(path).toLowerCase();
        for (var i = 0; i < entries.length; i++) if (entries[i].name.toLowerCase() === name) return entries[i];
        return null;
    }
    function mkdirs(path) {
        if (!safePath(path, true)) fail("Invalid SD directory.");
        var parts = path.substring(1).split("/");
        var built = "";
        for (var i = 0; i < parts.length; i++) {
            built += "/" + parts[i];
            var info = stat(built);
            if (info && !info.isDirectory) fail("A file blocks directory " + built);
            if (!info && !storage.mkdir(sd(built))) fail("Cannot create SD directory " + built);
        }
    }
    function space() {
        var value = storage.spaceSDCard();
        if (!value || !integer(value.total) || !value.total || !integer(value.free)) fail("Insert a mounted microSD card.");
        storage.readdir(sd("/"), { withFileTypes: true });
        return value.free * 1024; // Bruce 1.17 reports KiB, not bytes.
    }
    function parseJSON(text) {
        if (typeof text !== "string" || text.length > JSON_LIMIT) fail("JSON exceeds the 64 KiB app limit.");
        var depth = 0, quoted = false, escaped = false;
        for (var i = 0; i < text.length; i++) {
            var c = text.charAt(i);
            if (quoted) {
                if (escaped) escaped = false;
                else if (c === "\\") escaped = true;
                else if (c === '"') quoted = false;
            } else if (c === '"') quoted = true;
            else if (c === "{" || c === "[") { depth++; if (depth > 12) fail("JSON nesting is too deep."); }
            else if (c === "}" || c === "]") { depth--; if (depth < 0) fail("Invalid JSON."); }
        }
        if (quoted || depth) fail("Incomplete JSON.");
        return JSON.parse(text);
    }
    function readJSON(path) {
        var info = stat(path);
        if (!info) return null;
        if (info.isDirectory || info.size > JSON_LIMIT) fail("Invalid T-Store metadata file.");
        return parseJSON(storage.read(sd(path)));
    }
    function saveJSON(path, value) {
        var text = JSON.stringify(value);
        if (text.length > JSON_LIMIT) fail("Metadata too large.");
        var temp = ROOT + "/metadata.tmp";
        if (stat(temp)) storage.remove(sd(temp));
        if (!storage.write(sd(temp), text, "write") || storage.read(sd(temp)) !== text) fail("SD metadata write failed.");
        var backup = path + ".bak";
        if (stat(backup)) { if (!storage.remove(sd(backup))) fail("Cannot rotate metadata backup."); }
        var existed = stat(path);
        if (existed && !storage.rename(sd(path), backup)) fail("Cannot back up metadata.");
        if (!storage.rename(sd(temp), path)) {
            if (existed) storage.rename(sd(backup), path);
            fail("Cannot save metadata; previous data retained.");
        }
    }
    function initialize() {
        space();
        mkdirs(ROOT + "/cache");
        mkdirs(ROOT + "/downloads");
        var saved = null;
        try { saved = readJSON(ROOT + "/settings.json"); } catch (ignore) {}
        if (!saved) { try { saved = readJSON(ROOT + "/settings.json.bak"); } catch (ignore2) {} }
        if (saved && safeDestination(saved.destination)) state.destination = saved.destination;
        if (saved && saved.recent && typeof saved.recent.length === "number") {
            for (var i = 0; i < saved.recent.length && i < 10; i++) {
                var r = saved.recent[i];
                if (r && safeRepo(r.repo) && shaId(r.commit) && shaId(r.tree)) state.recent.push(r);
            }
        }
    }
    function saveSettings() { saveJSON(ROOT + "/settings.json", { destination: state.destination, recent: state.recent }); }
    function collect() { if (api.gc) api.gc(); }
    function progress(title, text) {
        if (!display) return;
        display.fill(api.background || 0);
        display.setTextSize(1);
        display.setTextColor(api.foreground || 65535);
        display.drawText(title, 8, 8);
        display.drawText(text.substring(0, 100), 8, 28);
    }
    function ensureWifi() {
        if (state.offline) fail("Offline mode is enabled. Cached folders can still be browsed.");
        if (!wifi.connected() && !wifi.connectDialog()) fail("Wi-Fi connection cancelled.");
        if (!wifi.connected()) fail("Wi-Fi is not connected.");
    }
    function request(url, binary) {
        if (url.substring(0, 23) !== "https://api.github.com/" && url.substring(0, 34) !== "https://raw.githubusercontent.com/") fail("Only public GitHub HTTPS endpoints are allowed.");
        ensureWifi();
        var response = wifi.httpFetch(url, { method: "GET", responseType: binary ? "binary" : "text",
            headers: ["User-Agent", "T-Store-Bruce/1.17", "Accept", binary ? "application/octet-stream" : "application/vnd.github+json"] });
        var status = response.status;
        if (typeof status !== "number") status = response.response;
        if (status !== 200) {
            if (status === 403 || status === 429) fail("GitHub rate limit or access denied. Try again later; no token is required.");
            fail("GitHub HTTP " + status + ". Redirects and private repositories are not supported.");
        }
        if (binary) {
            if (!response.body || typeof response.body.length !== "number" || typeof response.body === "string") fail("Bruce binary HTTP API is unavailable.");
            if (response.body.length > FILE_LIMIT) fail("File exceeds 96 KiB.");
        } else if (typeof response.body !== "string" || response.body.length > JSON_LIMIT) fail("Listing too large. Open a smaller repository/folder.");
        return response.body;
    }
    function getJSON(url) { var text = request(url, false); var value = parseJSON(text); text = null; collect(); return value; }
    function search(query, page) {
        if (!query || query.length > 64 || !integer(page) || page < 1 || page > 200) fail("Invalid search.");
        var cached;
        if (state.offline) {
            cached = readJSON(ROOT + "/cache/search.json");
            if (!cached || cached.query !== query || cached.page !== page) fail("This search page is not cached.");
            return cached;
        }
        progress("Search GitHub", query);
        var response = getJSON("https://api.github.com/search/repositories?q=" + encode(query, false) + "&per_page=5&page=" + page);
        if (!response.items || !integer(response.total_count)) fail("Invalid GitHub search response.");
        var results = [];
        for (var i = 0; i < response.items.length && i < PAGE_SIZE; i++) {
            var item = response.items[i];
            if (safeRepo(item.full_name)) results.push({ repo: item.full_name,
                description: typeof item.description === "string" ? item.description.substring(0, 160) : "" });
        }
        cached = { query: query, page: page, total: response.total_count, items: results };
        response = null; collect();
        saveJSON(ROOT + "/cache/search.json", cached);
        return cached;
    }
    function openRepo(repo) {
        if (!safeRepo(repo)) fail("Enter owner/repository, without a URL.");
        if (state.offline) {
            for (var i = 0; i < state.recent.length; i++) if (state.recent[i].repo === repo) return state.recent[i];
            fail("Repository is not in recent cached repositories.");
        }
        progress("Open GitHub repository", repo);
        var meta = getJSON("https://api.github.com/repos/" + repo);
        if (!meta.default_branch || meta.default_branch.length > 100) fail("Repository has no usable default branch.");
        var ref = getJSON("https://api.github.com/repos/" + repo + "/git/ref/heads/" + encode(meta.default_branch, false));
        if (!ref.object || ref.object.type !== "commit" || !shaId(ref.object.sha)) fail("GitHub returned an invalid commit.");
        var entry = { repo: repo, commit: ref.object.sha, tree: ref.object.sha };
        var recent = [entry];
        for (var j = 0; j < state.recent.length && recent.length < 10; j++)
            if (state.recent[j].repo !== repo) recent.push(state.recent[j]);
        state.recent = recent; saveSettings();
        return entry;
    }
    function normalizeTree(body, prefix) {
        if (!body || !body.tree || typeof body.tree.length !== "number" || body.truncated) fail("GitHub listing is truncated or invalid. Select a smaller folder.");
        if (body.tree.length > NODE_LIMIT) fail("Folder exceeds 256 entries. Select a smaller folder.");
        var out = [];
        for (var i = 0; i < body.tree.length; i++) {
            var item = body.tree[i];
            if (!safePath(item.path, false) || !shaId(item.sha)) continue;
            var folder = item.type === "tree" && item.mode === "040000";
            if (!folder && (item.type !== "blob" || (item.mode !== "100644" && item.mode !== "100755"))) continue;
            var full = prefix ? prefix + "/" + item.path : item.path;
            if (!safePath(full, false)) continue;
            if (!folder && (!integer(item.size) || item.size < 1)) continue;
            var duplicate = false;
            for (var j = 0; j < out.length; j++) if (out[j].path.toLowerCase() === full.toLowerCase()) duplicate = true;
            if (duplicate) fail("Conflicting filenames in this GitHub folder.");
            out.push({ path: full, sha: item.sha, folder: folder, size: folder ? 0 : item.size });
        }
        return out;
    }
    function tree(repo, treeId, prefix, recursive) {
        if (!safeRepo(repo) || !shaId(treeId) || (prefix && !safePath(prefix, false))) fail("Invalid repository folder.");
        var cache = ROOT + "/cache/" + treeId + (recursive ? "-recursive" : "") + ".json";
        var body = null;
        try { body = readJSON(cache); if (body) normalizeTree(body, prefix); }
        catch (ignore) { body = null; }
        if (!body && state.offline) fail("This folder is not cached.");
        if (!body) {
            progress("Reading GitHub folder", prefix || repo);
            body = getJSON("https://api.github.com/repos/" + repo + "/git/trees/" + treeId + (recursive ? "?recursive=1" : ""));
            normalizeTree(body, prefix); // Validate before writing the cache.
            saveJSON(cache, body);
        }
        return normalizeTree(body, prefix);
    }

    /* Standard SHA-256 for downloaded bytes and SD read-back. Not a publisher signature. */
    function sha256(bytes) {
        var K = [1116352408,1899447441,3049323471,3921009573,961987163,1508970993,2453635748,2870763221,
            3624381080,310598401,607225278,1426881987,1925078388,2162078206,2614888103,3248222580,
            3835390401,4022224774,264347078,604807628,770255983,1249150122,1555081692,1996064986,
            2554220882,2821834349,2952996808,3210313671,3336571891,3584528711,113926993,338241895,
            666307205,773529912,1294757372,1396182291,1695183700,1986661051,2177026350,2456956037,
            2730485921,2820302411,3259730800,3345764771,3516065817,3600352804,4094571909,275423344,
            430227734,506948616,659060556,883997877,958139571,1322822218,1537002063,1747873779,
            1955562222,2024104815,2227730452,2361852424,2428436474,2756734187,3204031479,3329325298];
        var H = [1779033703,3144134277,1013904242,2773480762,1359893119,2600822924,528734635,1541459225];
        var words = [], size = bytes.length, total = Math.floor((size + 72) / 64) * 64;
        function rotate(x, n) { return (x >>> n) | (x << (32 - n)); }
        for (var offset = 0; offset < total; offset += 64) {
            var j;
            for (j = 0; j < 16; j++) {
                var word = 0;
                for (var k = 0; k < 4; k++) {
                    var position = offset + j * 4 + k;
                    var b = position < size ? bytes[position] : position === size ? 128 : 0;
                    if (position >= total - 4) b = (size * 8) >>> ((total - position - 1) * 8) & 255;
                    word = (word << 8) | b;
                }
                words[j] = word;
            }
            for (j = 16; j < 64; j++) {
                var x = words[j - 15], y = words[j - 2];
                words[j] = (words[j - 16] + (rotate(x,7) ^ rotate(x,18) ^ (x >>> 3)) + words[j - 7] +
                    (rotate(y,17) ^ rotate(y,19) ^ (y >>> 10))) | 0;
            }
            var a=H[0], b0=H[1], c=H[2], d=H[3], e=H[4], f=H[5], g=H[6], h=H[7];
            for (j = 0; j < 64; j++) {
                var t1 = (h + (rotate(e,6)^rotate(e,11)^rotate(e,25)) + ((e&f)^((~e)&g)) + K[j] + words[j]) | 0;
                var t2 = ((rotate(a,2)^rotate(a,13)^rotate(a,22)) + ((a&b0)^(a&c)^(b0&c))) | 0;
                h=g; g=f; f=e; e=(d+t1)|0; d=c; c=b0; b0=a; a=(t1+t2)|0;
            }
            H[0]=(H[0]+a)|0; H[1]=(H[1]+b0)|0; H[2]=(H[2]+c)|0; H[3]=(H[3]+d)|0;
            H[4]=(H[4]+e)|0; H[5]=(H[5]+f)|0; H[6]=(H[6]+g)|0; H[7]=(H[7]+h)|0;
        }
        var result = "", digits = "0123456789abcdef";
        for (var i = 0; i < 8; i++) for (var n = 7; n >= 0; n--) result += digits.charAt((H[i] >>> (n * 4)) & 15);
        return result;
    }
    function plan(repo, folder) {
        var nodes = tree(repo.repo, folder.sha, folder.prefix, true);
        var files = [], bytes = 0, skipped = 0;
        for (var i = 0; i < nodes.length; i++) {
            var node = nodes[i];
            if (node.folder) continue;
            if (!supported(node.path) || node.size > FILE_LIMIT) { skipped++; continue; }
            files.push(node); bytes += node.size;
            if (files.length > PLAN_LIMIT) fail("Select a smaller folder: maximum 64 copied files.");
        }
        return { files: files, bytes: bytes, skipped: skipped, prefix: folder.prefix };
    }
    function destinationFor(node, prefix) {
        var strip = prefix ? parent("/" + prefix).length : 0;
        if (strip === 1) strip = 0;
        var relative = prefix ? node.path.substring(strip) : node.path;
        if (!safePath(relative, false) || !safeDestination(state.destination)) fail("Unsafe destination.");
        var output = state.destination + "/" + relative;
        if (!safePath(output, true)) fail("Destination path is too long.");
        return output;
    }
    function copy(repo, selection) {
        if (!safeRepo(repo.repo) || !shaId(repo.commit)) fail("Invalid repository revision.");
        ensureWifi();
        if (!selection.files || !selection.files.length || selection.files.length > PLAN_LIMIT) fail("No supported files selected.");
        var bytes = 0;
        for (var i = 0; i < selection.files.length; i++) {
            var candidate = selection.files[i];
            if (!safePath(candidate.path, false) || !supported(candidate.path) || !integer(candidate.size) || candidate.size < 1 || candidate.size > FILE_LIMIT) fail("Unsupported selected file.");
            bytes += candidate.size;
            destinationFor(candidate, selection.prefix);
        }
        if (space() < bytes + FILE_LIMIT + 32768) fail("Not enough microSD free space.");
        var result = { copied: 0, existing: 0, cancelled: false };
        var temp = ROOT + "/downloads/file.part";
        for (var index = 0; index < selection.files.length; index++) {
            if (keyboard.getEscPress()) { result.cancelled = true; break; }
            var node = selection.files[index];
            var target = destinationFor(node, selection.prefix);
            mkdirs(parent(target));
            if (stat(target)) { result.existing++; continue; }
            progress("Copy " + (index + 1) + "/" + selection.files.length, node.path + " (" + node.size + " bytes)");
            var payload = null, readBack = null;
            try {
                payload = request("https://raw.githubusercontent.com/" + repo.repo + "/" + repo.commit + "/" + encode(node.path, true), true);
                if (payload.length !== node.size) fail("Downloaded file size does not match the pinned GitHub tree.");
                var hash = sha256(payload);
                if (keyboard.getEscPress()) { result.cancelled = true; break; }
                if (stat(temp) && !storage.remove(sd(temp))) fail("Cannot clear temporary download.");
                if (!storage.write(sd(temp), payload, "write")) fail("SD download write failed.");
                payload = null; collect();
                readBack = storage.read(sd(temp), true);
                if (readBack.length !== node.size || sha256(readBack) !== hash) fail("SD read-back SHA-256 verification failed.");
                readBack = null; collect();
                if (keyboard.getEscPress()) { result.cancelled = true; break; }
                if (stat(target)) { result.existing++; continue; }
                // Native SD/FAT rename refuses an already-existing destination.
                if (!storage.rename(sd(temp), target)) fail("Cannot publish file; existing files were preserved.");
                result.copied++;
                var receipt = JSON.stringify({ repo: repo.repo, commit: repo.commit, source: node.path, path: target,
                    size: node.size, sha256: hash, publisherVerified: false }) + "\n";
                var log = ROOT + "/downloads.jsonl";
                var logInfo = stat(log);
                if (logInfo && logInfo.size > 262144) fail("Download log full. Copied file retained.");
                if (!storage.write(sd(log), receipt, "append")) fail("Download log failed. Copied file retained.");
            } catch (error) {
                fail("Stopped after " + result.copied + " copied file(s): " + error.message);
            } finally {
                payload = null; readBack = null;
                try { if (stat(temp)) storage.remove(sd(temp)); } catch (ignore) {}
                collect();
            }
        }
        return result;
    }
    function message(title, text) { dialog.viewText(text, title); }
    function choose(title, options) {
        progress("T-Store / " + title, "Select with the encoder. Back returns.");
        return dialog.choice(options);
    }
    function confirmCopy(repo, selection) {
        if (!selection.files.length) { message("Nothing to copy", "No supported files under 96 KiB in this selection."); return; }
        message("Copy selection", "Repository: " + repo.repo + "\nCommit: " + repo.commit + "\nFiles: " + selection.files.length +
            "\nBytes: " + selection.bytes + "\nDestination: " + state.destination + "\nUnsupported/large files skipped: " + selection.skipped +
            "\n\nJS scripts are copied as data and never run automatically. Review the repository's license and code yourself. Existing files are skipped. SHA-256 checks the SD write, not publisher identity. Back cancels between requests; an active HTTP request is blocking.");
        if (choose("Confirm", [["Copy to microSD", "copy"], ["Cancel", "cancel"]]) !== "copy") return;
        var result = copy(repo, selection);
        message(result.cancelled ? "Copy cancelled" : "Copy complete", result.copied + " copied; " + result.existing +
            " existing files skipped.\nCompleted copies remain on SD. Open installed JS scripts yourself through Bruce's JS Interpreter.");
    }
    function editDestination() {
        var input = keyboard.keyboard(state.destination, 100, "SD destination, e.g. /scripts");
        if (!input) return;
        if (!safeDestination(input)) fail("Choose a safe absolute SD path; the metadata directory is reserved.");
        state.destination = input; saveSettings();
    }
    function browse(repo) {
        var stack = [{ sha: repo.tree, prefix: "" }], page = 0;
        while (stack.length) {
            var folder = stack[stack.length - 1];
            var nodes = tree(repo.repo, folder.sha, folder.prefix, false);
            var menu = [["Copy this folder", "folder"], ["SD destination", "destination"]];
            var first = page * 8;
            for (var i = first; i < nodes.length && i < first + 8; i++) {
                var item = nodes[i];
                var label = (item.folder ? "[+] " : supported(item.path) && item.size <= FILE_LIMIT ? "" : "[blocked] ") + basename(item.path);
                menu.push([label, "item:" + i]);
            }
            if (page) menu.push(["Previous page", "previous"]);
            if (first + 8 < nodes.length) menu.push(["Next page", "next"]);
            menu.push(["Back", "back"]);
            var selection = choose(folder.prefix || repo.repo, menu);
            if (!selection || selection === "back") { stack.pop(); page = 0; }
            else if (selection === "previous") page--;
            else if (selection === "next") page++;
            else if (selection === "destination") editDestination();
            else if (selection === "folder") confirmCopy(repo, plan(repo, folder));
            else if (selection.substring(0, 5) === "item:") {
                var number = Number(selection.substring(5));
                if (!integer(number) || number >= nodes.length) continue;
                var node = nodes[number];
                if (node.folder) {
                    if (stack.length >= 20) fail("Folder depth limit reached.");
                    stack.push({ sha: node.sha, prefix: node.path }); page = 0;
                } else if (!supported(node.path) || node.size > FILE_LIMIT) message("File blocked", "Native binaries, firmware, ARM FAPs, archives, source files and files over 96 KiB are not installed. Bruce .js files are allowed only as explicit data copies.");
                else confirmCopy(repo, { files: [node], bytes: node.size, skipped: 0, prefix: node.path });
            }
        }
    }
    function searchUI() {
        var query = keyboard.keyboard("", 64, "Search public GitHub repositories");
        if (!query) return;
        var page = 1;
        while (true) {
            var result = search(query, page);
            var options = [];
            for (var i = 0; i < result.items.length; i++) options.push([result.items[i].repo, "repo:" + result.items[i].repo]);
            if (page > 1) options.push(["Previous results", "previous"]);
            if (page * PAGE_SIZE < result.total && page < 200) options.push(["Next results", "next"]);
            options.push(["Back", "back"]);
            if (!result.items.length) message("GitHub search", "No matching repositories.");
            var selected = choose("GitHub results " + page, options);
            if (!selected || selected === "back") return;
            if (selected === "previous") page--;
            else if (selected === "next") page++;
            else if (selected.substring(0, 5) === "repo:") browse(openRepo(selected.substring(5)));
        }
    }
    function apiCheck() {
        if (!wifi || typeof wifi.httpFetch !== "function" || typeof wifi.connected !== "function" || typeof wifi.connectDialog !== "function" ||
            !storage || typeof storage.spaceSDCard !== "function" || typeof storage.readdir !== "function" || typeof storage.rename !== "function" ||
            !dialog || typeof dialog.choice !== "function" || typeof dialog.viewText !== "function" ||
            !keyboard || typeof keyboard.keyboard !== "function" || typeof keyboard.getEscPress !== "function") fail("This app requires the Bruce 1.17 JavaScript module API.");
    }
    function run() {
        try { apiCheck(); initialize(); }
        catch (startError) { message("T-Store cannot start", startError.message); return; }
        while (true) {
            try {
                var selected = choose("Bruce 1.17", [["Connect Wi-Fi", "wifi"], ["Search GitHub", "search"], ["Open owner/repo", "open"],
                    ["Recent repositories", "recent"], ["Choose SD destination", "destination"],
                    [state.offline ? "Offline: ON" : "Offline: OFF", "offline"], ["Download records", "records"], ["About / limits", "about"], ["Exit", "exit"]]);
                if (!selected || selected === "exit") return;
                if (selected === "wifi") { state.offline = false; wifi.connectDialog(); }
                else if (selected === "search") searchUI();
                else if (selected === "open") { var repo = keyboard.keyboard("", 140, "GitHub owner/repository"); if (repo) browse(openRepo(repo)); }
                else if (selected === "destination") editDestination();
                else if (selected === "offline") state.offline = !state.offline;
                else if (selected === "recent") {
                    var choices = [];
                    for (var i = 0; i < state.recent.length; i++) choices.push([state.recent[i].repo, String(i)]);
                    choices.push(["Back", "back"]);
                    var recent = choose("Recent", choices);
                    if (recent && recent !== "back") { var index = Number(recent); if (integer(index) && index < state.recent.length) browse(state.recent[index]); }
                } else if (selected === "records") {
                    var file = ROOT + "/downloads.jsonl", info = stat(file);
                    if (info && info.size <= JSON_LIMIT) message("Download records", storage.read(sd(file)));
                    else message("Download records", info ? "Log is too large for this viewer. Read " + file + " from the SD card." : "No copied files yet.");
                } else if (selected === "about") message("T-Store for Bruce", "Public GitHub repository browser for Bruce 1.17. Copy one file or selected folder to microSD; no catalog required.\n\n96 KiB per file, 256 tree nodes, 64 copied files per folder plan. Blocking HTTP: cancellation between requests only. No native firmware or FAP installation. HTTPS uses Bruce's existing networking API; this app does not configure or disable certificate checks. Hardware testing is still required. Metadata: " + ROOT);
            } catch (error) { message("T-Store", error.message || String(error)); }
            collect();
        }
    }
    return { run: run, initialize: initialize, search: search, openRepo: openRepo, tree: tree, plan: plan, copy: copy,
        safePath: safePath, safeRepo: safeRepo, safeDestination: safeDestination, supported: supported,
        parseJSON: parseJSON, sha256: sha256, destinationFor: destinationFor, state: state };
}

if (typeof module !== "undefined" && module.exports) {
    module.exports = createTStore;
} else {
    createTStore({ wifi: require("wifi"), storage: require("storage"), dialog: require("dialog"),
        keyboard: require("keyboard"), display: require("display"),
        foreground: typeof BRUCE_PRICOLOR !== "undefined" ? BRUCE_PRICOLOR : 65535,
        background: typeof BRUCE_BGCOLOR !== "undefined" ? BRUCE_BGCOLOR : 0,
        gc: typeof gc === "function" ? gc : null }).run();
}
