"""Share the proven Bruce UI/storage helpers without changing the stock app."""
from pathlib import Path
root = Path(__file__).resolve().parents[2]
old = (root.parent / 'Bruce-TStore/T-Store.js').read_text()
head = old[:old.index('    function request(')]
head = head[:head.index('    function supported(')] + head[head.index('    function encode('):]
head = head.replace('function createTStore(api)', 'function createLargeTStore(api)')
head = head.replace('var FILE_LIMIT = 98304;', 'var FILE_LIMIT = 2147483647;')
head = head.replace('    var NODE_LIMIT = 256;\n', '').replace('    var PLAN_LIMIT = 64;\n', '')
head = head.replace('JSON_LIMIT = 65536', 'JSON_LIMIT = 131072')
head = head.replace('path.length > 190', 'path.length > 512').replace('part.length > 80', 'part.length > 100')
head = head.replace('/* T-Store for Bruce 1.17.', '/* T-Store Large for the custom native Bruce build.')
search = old[old.index('    function search(query, page)'):old.index('    function normalizeTree(')]
search = search.replace('var entry = { repo: repo, commit: ref.object.sha, tree: ref.object.sha };', '''var commit = getJSON("https://api.github.com/repos/" + repo + "/git/commits/" + ref.object.sha);
        if (!commit.tree || !shaId(commit.tree.sha)) fail("Invalid commit tree.");
        var entry = { repo: repo, commit: ref.object.sha, tree: commit.tree.sha };''')
tail = (root / 'tools/tstore/large-ui.js').read_text()
out = root / 'app/T-Store-Large.js'
out.parent.mkdir(exist_ok=True)
out.write_text(head + '''    function nativeCall(method, request) {
        var result = JSON.parse(method(JSON.stringify(request)));
        if (!result || !result.ok) fail(result && result.error || "Native operation failed.");
        return result;
    }
    function getJSON(url) {
        ensureWifi();
        var projection = url.indexOf("/search/repositories?") >= 0 ? "search" :
            url.indexOf("/git/ref/") >= 0 ? "ref" : url.indexOf("/git/commits/") >= 0 ? "commit" : "repository";
        var result = nativeCall(wifi.tstoreFetch, {url: url, projection: projection});
        return parseJSON(result.body);
    }
''' + search + tail, encoding='utf-8')
print(out)
