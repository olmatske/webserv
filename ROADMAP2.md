# Request handling + responses

### My part

Request handling + responses:
- Route selection and applying configuration
- GET/static files, POST/uploads, DELETE
- redirects, index files, directory listings, error pages
- response status, headers, body, and serialization

> Scope note: **no CGI in this roadmap.** `README.md` still lists CGI under this part, but `ROADMAP2.md` is newer. CGI is someone else's responsibility unless the team says otherwise.

---

## 1. Mental model: where my code sits

```text
TCP bytes
  -> HttpRequest parser              (Anshuval / ombilica)   NOT MINE
  -> a complete HttpRequest
  -> ResponseBuilder                 (MINE)
       -> pick the ServerConfig      (Config::matchServer)
       -> pick the LocationConfig    (ServerConfig::matchLocation)
       -> redirect? method allowed? GET / POST / DELETE?
       -> build an HttpResponse      (MINE)
  -> HttpResponse::serialize()       (MINE)
  -> send the bytes                 (ombilica)               NOT MINE
```

My code is the middle: **one complete `HttpRequest` + the matching `ServerConfig` in, one serialized HTTP response out.**

Important: `HttpResponse` should be a dumb data object (status, headers, body, serialize). All the routing decisions belong in `ResponseBuilder`. Do not mix them.

---

## 2. What already exists, in plain English

| File | What it represents | Current state | Mine? |
|---|---|---|---|
| `inc/Config.hpp` + `src/config/Config.cpp` | The whole `.conf` file: a list of `server { }` blocks | Header exists, `.cpp` empty | `matchServer()` is marked mine |
| `inc/ServerConfig.hpp` + `src/config/ServerConfig.cpp` | One `server { }` block | Header exists, `.cpp` empty | `matchLocation()`, `getErrorPage()` are mine |
| `inc/LocationConfig.hpp` + `src/config/LocationConfig.cpp` | One `location { }` block | Partly implemented | Predicates/getters are mine; parser setters unclear |
| `inc/HttpRequest.hpp` + `src/config/HttpRequest.cpp` | One parsed HTTP request | Header exists, `.cpp` empty | I only consume it; parser is not mine |
| `UploadedFile` inside `HttpRequest.hpp` | One file from a multipart POST | Struct exists | Mine to consume for uploads |
| `inc/HttpResponse.hpp` + `src/HttpResponse.cpp` | One outgoing HTTP response | Header is invalid (`#include <>`), `.cpp` empty | **Mine to design and implement** |
| `inc/MimeTypes.hpp` | Extension -> `Content-Type` lookup | Completely empty | Dependency; owner to agree |
| `inc/ErrorPages.hpp` | Default/custom error page HTML | Completely empty | Dependency; owner to agree |
| `src/main.cpp` | Program entry point / wiring | Empty | Not mine |
| `src/network/` | Sockets + event loop | Empty placeholder | Not mine (ombilica) |
| `src/http/` | HTTP request parser area | Empty placeholder | Not mine (Anshuval) |
| `src/response/` | Response code area | Empty placeholder | **My area** |
| `conf/default.conf` | Example nginx-style config | Exists | Reference for behavior |

There is currently **no Makefile, no `www/` directory, and no tests**. The 42 project will eventually need all three, but they are team-level decisions.

---

## 3. The classes one by one

### `Config` — the whole config file

Owns `std::vector<ServerConfig> _servers`. `parse(filePath)` is the parser teammate's job.

I need:

- `getServers()` indirectly, to understand what servers exist.
- `matchServer(listenHost, listenPort, serverName)` — **mine**.

`matchServer` answers: *"This connection arrived on host/port X with `Host: name`, which `server { }` block should handle it?"* It is needed for virtual hosts (two `server` blocks on the same port with different `server_name`). If nothing matches, fall back to the first server on that host/port.

### `ServerConfig` — one `server { }` block

Fields:

- `_listenHost`, `_listenPort` — where the network layer listens. Not really my logic, but the network teammate needs them.
- `_serverNames` — values matched against the HTTP `Host` header.
- `_clientMaxBodySize` — maximum request body. The parser enforces 413, but I may double-check in POST.
- `_errorPages` — `map<int status, string filePath>` for custom error bodies.
- `_locations` — the route table.

I need:

- `matchLocation(path)` — **mine**: choose the `LocationConfig` whose `_location` is the longest prefix of the request path. This is the core of routing.
- `getErrorPage(status)` — **mine**: return the configured file path for an error status, or `""`.
- `getLocations()` — to iterate and implement `matchLocation`.
- `getClientMaxBodySize()` — for POST safety checks.
- `getServerNames()` — for `Config::matchServer`.

### `LocationConfig` — one `location { }` block

This is the per-route rulebook:

- `_location` — URL prefix, e.g. `/uploads`.
- `_root` — directory on disk that this URL prefix maps to.
- `_index` — files to try when the request maps to a directory.
- `_allowedMethods` — set of allowed methods; anything else gets `405`.
- `_autoindex` — if no index file exists, generate a directory listing.
- `_returnCode` + `_returnPage` — redirect, e.g. `301 /new-page`.
- `_uploadStore` — where POSTed files are saved.
- `_cgi` — extension -> interpreter. **Not my scope now.**

I need these predicates:

- `isMethodAllowed(method)` — `set.count(method) > 0`.
- `hasReturnCode()` — `returnCode != 0`.
- `hasUploadStore()` — already implemented.
- `isCgi()` / `getCgiPath()` — declared, but not used by my handlers if CGI is not mine. Still implement them simply (map lookup) so the file compiles.

Current state of `LocationConfig.cpp`:

- Constructors, assignment, simple setters/getters are done.
- `addIndex`, `addAllowedMethods`, `setCgi` are empty.
- `isMethodAllowed`, `hasReturnCode`, `isCgi`, `getCgiPath` have **no return statement** — this is undefined behavior and will fail with `-Werror`. Fix these before building anything.

### `HttpRequest` — one parsed request

The parser fills it; I only read it. Useful getters:

- `getMethod()` — dispatch: GET / POST / DELETE / unknown.
- `getPath()` — likely the decoded path used for filesystem lookup.
- `getRawPath()` — likely the original path; useful for `Location` headers and redirects.
- `getQueryString()` — usually irrelevant for static files; do not forget to strip it from paths.
- `getHeader("Host")`, `getHeader("Content-Type")`, `getHeader("Connection")` — server selection, POST handling, keep-alive.
- `getBody()` — raw POST body.
- `getUploadedFiles()` — parsed multipart files.

Parser methods (`appendData`, `reset`, `isComplete`, etc.) are **not mine**.

Critical unknown: does the parser percent-decode `getPath()`? Does it normalize `..`? Does `getHeader()` ignore case? These must be answered before writing path handling; otherwise security checks may be wrong.

### `UploadedFile` — one multipart file

Fields:

- `fieldName` — the form field name (`file` in `curl -F "file=@x.txt"`).
- `fileName` — the client's original filename.
- `contentType` — the part's MIME type.
- `data` — the actual file bytes.

I use this to save POST uploads. Never trust `fileName`: strip directories, reject `.` / `..`, and never let it escape `upload_store`.

### `HttpResponse` — one outgoing response (mine)

`inc/HttpResponse.hpp` currently contains only ASCII art and `#include <>`, so the project cannot compile that header. Replace it with a real class.

Keep it simple:

```cpp
class HttpResponse
{
    public:
        HttpResponse();
        ~HttpResponse();

        void        setStatus(int code);
        int         getStatus() const;

        void        setHeader(const std::string& name, const std::string& value);
        bool        hasHeader(const std::string& name) const;

        void        setBody(const std::string& body);
        const std::string& getBody() const;

        std::string serialize() const;
        void        reset();
};
```

It needs to produce exactly:

```text
HTTP/1.1 200 OK\r\n
Content-Type: text/html\r\n
Content-Length: 5\r\n
\r\n
hello
```

Rules:

- Every header line ends with `\r\n`; the blank line is also `\r\n`.
- Add `Content-Length` automatically from the body unless it is already set.
- No body for `204` and `304` (and `HEAD` responses).
- A reason phrase such as `OK`, `Not Found`, `Method Not Allowed`.
- The body is binary-safe (`std::string`, not C strings).
- `serialize()` is what the network teammate sends; it must not depend on anything else.

Do **not** put file reading, routing, or directory listing inside `HttpResponse`.

### `MimeTypes` and `ErrorPages` — missing dependencies

Both headers are empty. My response builder needs them:

- `MimeTypes`: extension -> `Content-Type`, with a fallback such as `application/octet-stream`.
- `ErrorPages`: a built-in HTML body for at least 400, 403, 404, 405, 413, 500, 501, 505.

`README.md` says Anshuval owns these, but they are empty. Agree on the exact interface (or write minimal versions yourself) before Phase 4.

### `main.cpp`, `src/network/`, `src/http/` — not mine

Do not implement the event loop or request parser. But agree on the integration contract:

- Who calls `ResponseBuilder` and with what arguments?
- Who creates the error response when the parser fails and there is no complete `HttpRequest`?
- Who adds `Connection: keep-alive` / `Connection: close`, and who decides socket lifetime?

---

## 4. Files I will own

```text
inc/HttpResponse.hpp                 (replace the invalid header)
src/response/HttpResponse.cpp        (or keep the existing src/HttpResponse.cpp; choose one)
inc/ResponseBuilder.hpp              (new)
src/response/ResponseBuilder.cpp     (new)
tests/ or scratch/                   (response/routing tests)
www/                                 (test fixtures; coordinate with team)
```

`src/response/.gitkeep` suggests `src/response/` is my area. `src/HttpResponse.cpp` was created at the repository root; either move it into `src/response/` or keep it and tell the Makefile owner. Do not leave two copies.

---

## 5. Contracts to agree before coding

- [ ] C++17 and compile flags: `-std=c++17 -Wall -Wextra -Werror` (or team's variant).
- [ ] Who owns the Makefile? It does not exist yet.
- [ ] Parser: is `getPath()` percent-decoded? Is `getRawPath()` the untouched target? Is `..` already normalized?
- [ ] Parser: does `getHeader()` work case-insensitively? How are duplicate headers handled?
- [ ] Parser: is `getPath()` always absolute (starts with `/`)? Is the query string already separated?
- [ ] MimeTypes / ErrorPages: who implements them, and what are their exact function signatures?
- [ ] Network: what is the `ResponseBuilder` entry point? Does it pass `ServerConfig` directly, or call `Config::matchServer` first?
- [ ] Who adds `Connection`, `Date`, and `Server` headers? Who decides keep-alive?
- [ ] Config defaults: if a `location` has no `root`, `index`, or `allowed_methods`, what should happen? Does the parser fill defaults, or must I?
- [ ] Location matching: is a plain longest-prefix match enough, or must `/upload` not match `/uploads`? Define it.
- [ ] POST: multipart only, or also raw/urlencoded bodies? Save which filename? Overwrite existing files? `201` or `200`?
- [ ] POST: what if `upload_store` is missing or a file write fails? Suggested: `403` and `500`.
- [ ] DELETE: files only? Directory -> `403`? Success -> `204` or `200`?
- [ ] Error page paths like `./www/404.html` are relative to what: repository root or process working directory?
- [ ] CGI: confirmed not mine. Who dispatches `.py` requests, and what should my router do when it sees one?

---

## 6. Roadmap

### Phase 0 — Unblock and agree (half a day)

- [ ] Read the 42 webserv subject and list the mandatory methods/status codes.
- [ ] Replace the invalid `HttpResponse.hpp` with a real header (include guard, includes, class).
- [ ] Make `LocationConfig.cpp` compile: implement the missing return statements and predicates.
- [ ] Ask the team the contract questions above.
- [ ] Agree file layout and build command.

**Done when:** every current `.cpp` compiles with the agreed flags (linking may still fail because `main()` is empty).

### Phase 1 — `HttpResponse` data + serializer (1 day)

- [ ] Implement status code + reason phrase.
- [ ] Implement case-insensitive header storage (or a clear canonical policy).
- [ ] Implement `setBody` / `getBody`.
- [ ] Implement `serialize()` with CRLF, blank line, automatic `Content-Length`.
- [ ] Implement `reset()` for keep-alive reuse.
- [ ] Write a scratch test comparing exact output strings for 200, 204, 301, 404, 500.
- [ ] Test binary bodies and empty bodies.

**Done when:** a hardcoded exact-string test passes under `-Wall -Wextra -Werror`; no dependency on parser/network.

### Phase 2 — Routing helpers (1–2 days)

- [ ] Complete `LocationConfig`: `addIndex`, `addAllowedMethods`, `setCgi`, `isMethodAllowed`, `hasReturnCode`, `isCgi`, `getCgiPath`.
- [ ] Implement `ServerConfig::matchLocation(path)`:
  - iterate `_locations`;
  - keep the longest `_location` that is a prefix of `path`;
  - return `nullptr` if none;
  - decide and document boundary behavior (trailing slash, `/uploads` vs `/uploadsX`).
- [ ] Implement `ServerConfig::getErrorPage(status)`.
- [ ] Implement `Config::matchServer(host, port, serverName)`:
  - match listen host/port;
  - match `server_name` case-insensitively;
  - fall back to the first server on that port;
  - strip `:port` from the `Host` header before matching.
- [ ] Write scratch tests using manually built configs (setters are public; no parser needed).

**Done when:** tests pass for `/`, `/uploads`, `/uploads/sub`, `/old-page`, an unknown path, and two servers with different `server_name`s.

### Phase 3 — `ResponseBuilder` skeleton + error/redirect responses (1–2 days)

- [ ] Create `inc/ResponseBuilder.hpp` and `src/response/ResponseBuilder.cpp`.
- [ ] Entry point: `HttpResponse build(const HttpRequest& request, const ServerConfig& server) const;`.
- [ ] Add `HttpResponse buildError(int status, const ServerConfig& server) const;` for parser/network errors where no complete request exists.
- [ ] Dispatch order:
  1. match location;
  2. if `hasReturnCode()` -> redirect (`301`/`302`, `Location` header);
  3. if method not allowed -> `405` + `Allow` header;
  4. switch on method -> GET / POST / DELETE;
  5. unknown method -> `501`.
- [ ] Built-in error HTML fallback; custom error page lookup via `ServerConfig::getErrorPage()`.
- [ ] No location matched -> `404`.
- [ ] Unimplemented handlers -> `501` temporarily.

**Done when:** error, redirect, and 405 responses are correct with a real or fake request.

### Phase 4 — GET + static files (2 days)

- [ ] Resolve `root + request path` into a filesystem path.
- [ ] Reject path traversal (`..`, encoded variants, null bytes) with `403` or `400`.
- [ ] `stat` the target:
  - missing -> `404`;
  - no permission -> `403`;
  - regular file -> read it;
  - directory -> Phase 5.
- [ ] Read files in binary mode into `std::string`.
- [ ] Set `Content-Type` from `MimeTypes`; fallback `application/octet-stream`.
- [ ] Set `Content-Length`; return `200`.
- [ ] Create a small `www/` fixture tree: `index.html`, `404.html`, `dir/file.txt`, `uploads/`.

**Done when:** `curl -i` returns the exact bytes and sensible headers for existing, missing, forbidden, and binary files.

### Phase 5 — Directories, index files, autoindex, custom error pages (2 days)

- [ ] If the target is a directory and the URL lacks a trailing `/`: `301` to the same path plus `/` (keep the query string if reasonable).
- [ ] If it has a trailing `/`: try each `_index` file in order.
- [ ] If no index exists and `_autoindex` is on: generate an HTML listing.
  - escape displayed names;
  - URL-encode link targets;
  - show directories with a trailing `/`;
  - add a parent `../` link except at the root;
  - sort entries.
- [ ] If no index and `autoindex` is off: `403`.
- [ ] Custom error pages: load the file from `ServerConfig::getErrorPage()`; fall back to built-in HTML if missing/unreadable.
- [ ] Do not let an error-page failure recurse forever.

**Done when:** `/`, `/dir/`, `/uploads/` with autoindex, `/old-page`, and `/missing` all behave correctly with `curl`.

### Phase 6 — POST / uploads (2 days)

- [ ] Enforce `allowed_methods`; otherwise `405`.
- [ ] Check `upload_store` exists; otherwise `403` (or the team's chosen code).
- [ ] If `getUploadedFiles()` is non-empty:
  - for each file, sanitize `fileName` to a basename;
  - reject empty, `.`, `..`, and names containing `/` or `\`;
  - join with `upload_store`;
  - write `data` in binary mode;
  - return `201` (or team's chosen code) with a `Location` header;
  - handle multiple files.
- [ ] If there are no uploaded files: agree on behavior (raw body save vs `400`).
- [ ] Write failure -> `500`; oversized body -> `413` (parser, but verify).
- [ ] Test with `curl -F 'file=@test.txt' http://127.0.0.1:8080/uploads/`.

**Done when:** the uploaded file exists with identical bytes and the response is a valid 2xx.

### Phase 7 — DELETE (1 day)

- [ ] Resolve the path like GET.
- [ ] Missing -> `404`.
- [ ] Directory or no permission -> `403`.
- [ ] Regular file -> `unlink`, return `204` with no body (or team's chosen code).
- [ ] Verify the file is gone and path traversal is impossible.
- [ ] Test with `curl -X DELETE`.

**Done when:** deleting an uploaded file works; deleting a missing file and a directory behave as agreed.

### Phase 8 — Integration + hardening (2–3 days)

- [ ] Wire `ResponseBuilder` into ombilica's event loop; confirm the call signature and ownership.
- [ ] Confirm who sets `Connection`, `Date`, `Server`, and keep-alive behavior.
- [ ] Make sure parser errors produce a proper error response via `buildError`.
- [ ] Test path traversal: `../`, `%2e%2e`, `..%2f`, absolute paths, null bytes.
- [ ] Test large files, binary files, empty files, files without extensions.
- [ ] Test unknown methods (`PUT`, `PATCH`, `OPTIONS`), HTTP/1.0, missing `Host`.
- [ ] Run under valgrind / AddressSanitizer; check for leaks and fd leaks in my code paths.
- [ ] Run `curl`, a browser, and `siege` against the full server.
- [ ] Update `README.md` if the work split changed.

**Done when:** the team's end-to-end test checklist passes and my paths are leak-free.

---

## 7. First baby steps (start here)

1. **Read the subject** and write down the mandatory methods and status codes. Do not start coding before you know what is being tested.
2. **Fix `inc/HttpResponse.hpp`.** It currently does not compile. Add an include guard, include `<map>` and `<string>`, and declare the class from section 3.
3. **Write a tiny scratch test** that builds a 200 response and prints `serialize()`. Compile only what you need, without waiting for the team's Makefile:
   ```sh
   c++ -std=c++17 -Wall -Wextra -Werror -Iinc \
       src/HttpResponse.cpp scratch/http_response_test.cpp \
       -o /tmp/http_response_test
   /tmp/http_response_test
   ```
   Compare the output byte-for-byte with the expected response in section 3.
4. **Fix `LocationConfig.cpp`'s missing returns** and implement the predicates. This is small, independent work.
5. **Implement `ServerConfig::matchLocation`** and test it with manually constructed `ServerConfig`/`LocationConfig` objects. No parser is needed for this.
6. **Ask the team the open contract questions**, especially:
   - is `getPath()` decoded?
   - who implements `MimeTypes` / `ErrorPages`?
   - what is the `ResponseBuilder` entry point?
7. **Only after that**, create the `ResponseBuilder` skeleton and start with 404/405/redirect responses. Then do GET, then POST, then DELETE.

Do not try to build the whole pipeline at once. Each phase above is independently testable, and the first two phases need nothing from your teammates.

---

## 8. Useful test commands (once the server runs)

```sh
curl -i http://127.0.0.1:8080/
curl -i http://127.0.0.1:8080/missing
curl -i http://127.0.0.1:8080/old-page
curl -i http://127.0.0.1:8080/uploads/
curl -i -X POST -F 'file=@test.txt' http://127.0.0.1:8080/uploads/
curl -i -X DELETE http://127.0.0.1:8080/uploads/test.txt
curl -i -X POST http://127.0.0.1:8080/          # expect 405
curl -i --path-as-is http://127.0.0.1:8080/../../etc/passwd
```


