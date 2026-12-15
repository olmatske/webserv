# Request handling + responses

### My part (original ROADMAP2)

Request handling + responses:
- Route selection and applying configuration
- GET/static files, POST/uploads, DELETE
- redirects, index files, directory listings, error pages
- response status, headers, body, and serialization

### Scope update from `workload.md` (Dec 11, current team split)

`workload.md` is now the authoritative split. I am the **Request Handler** (~30–36% estimated):

- Server selection (listening socket + `Host` header) and location matching (longest prefix wins)
- Allowed methods check (`405`)
- GET: static files, index files, autoindex
- POST: uploads
- DELETE
- Redirects (`return`)
- Error pages (default + custom from config) — **one place for all error responses**
- Serialize a response to bytes (status line, headers, body)
- **CGI**: detect CGI by extension, build environment variables, create pipes / `fork` / `dup2` / `execve` / working directory, and turn CGI output headers into an HTTP response
- **CGI is shared:** mostly mine (detection, env, process setup, output parsing), with Network Core owning the pipe I/O in the poll loop, timeout handling, kill, `waitpid`, and fd cleanup

> Important: earlier we assumed "no CGI" because the first draft of ROADMAP2 omitted it. Both `README.md` and `workload.md` assign CGI mainly to the Request Handler; Network Core has the pipe-I/O share. **CGI is back in your scope** unless the team explicitly moves it.

Other roles (for context):

| Role | Owner | Scope | Share |
|---|---|---|---|
| Network Core | ombilica | Sockets, single `poll()` loop, connection state, buffers, timeouts, **CGI pipe I/O** | ~30–35% |
| Parser | Anshuval | HTTP request parsing, config file parsing, limits, keep-alive flag | ~29–34% |
| Request Handler | me | Routing, methods, uploads, autoindex, error pages, **CGI process + output**, response building | ~30–36% |

Integration and testing (~15–20% of total time) is shared work and not included in those numbers.

---

## 1. Mental model: who does what

```text
client socket
  Network Core (ombilica): recv() raw bytes
      -> Parser (Anshuval): HttpRequest::appendData(data, maxBodySize)
      <- COMPLETE / NEED_MORE / ERROR(code)

  Network Core: on COMPLETE, gives Handler:
      HttpRequest + which listening socket accepted the client (+ Config reference)

  Handler (me):
      Config::matchServer(listen host/port, Host header) -> ServerConfig
      ServerConfig::matchLocation(path)                   -> LocationConfig
      redirect? method allowed? GET / POST / DELETE / CGI?
      -> normal response: ResponseResult{ bytes, keepAlive }
      -> CGI request:     CgiJob{ pid, stdinFd, stdoutFd, requestBody, context }

  Network Core:
      normal response: send bytes, then keep or close connection using keepAlive
      CGI request:     poll() the pipe fds, write body to stdin, read stdout to EOF
                       -> on EOF: gives raw CGI output back to Handler
                       -> on timeout/disconnect: kill + waitpid + close pipes

  Handler (me):
      CGI raw output -> parse CGI headers -> HttpResponse -> ResponseResult
      timeout/malformed/exec failure -> 504 / 502 error response

  Network Core: send bytes
```

### Hard boundaries

- **Network Core** never parses HTTP, never chooses a status code or body, never reads files. It only moves bytes, tracks timeouts, and runs CGI pipe I/O in the poll loop.
- **Parser** never touches the filesystem or routing, never reads sockets. It produces `HttpRequest` + config data + parser error codes + keep-alive flag.
- **Handler (me)** never calls `recv`/`send`/`poll` and never reads/writes CGI pipes. I do read files for responses and I do `fork`/`execve` for CGI. I must not block on pipe or network I/O.
- All HTTP error responses (400, 403, 404, 405, 408, 413, 431, 500, 501, 502, 504, 505, …) are built in **my** code. Network only reports events or sends the finished buffer.

---

## 2. What exists now (Dec 14 state)

| File | What it represents | Current state | Mine? |
|---|---|---|---|
| `README.md` | Original architecture proposal | Exists | Reference |
| `workload.md` | Current team split (Dec 11) | Committed | Reference — **authoritative** |
| `inc/Config.hpp` + `src/config/Config.cpp` | Whole `.conf` file: list of `server { }` blocks | Header exists, `.cpp` empty | `matchServer()` is mine |
| `inc/ServerConfig.hpp` + `src/config/ServerConfig.cpp` | One `server { }` block | Header exists, `.cpp` empty | `matchLocation()`, `getErrorPage()` are mine |
| `inc/LocationConfig.hpp` + `src/config/LocationConfig.cpp` | One `location { }` block | Header updated with per-location body limit; `.cpp` is **out of sync** | Getters/predicates are mine; parser setters unclear |
| `inc/HttpRequest.hpp` + `src/config/HttpRequest.cpp` | One parsed request | Header has `_keepAlive` + `isKeepAlive()`; `.cpp` empty | I only consume it |
| `UploadedFile` inside `HttpRequest.hpp` | One file from multipart POST | Struct exists | Mine to consume for uploads |
| `inc/HttpResponse.hpp` + `src/HttpResponse.cpp` | One outgoing response | Header is invalid (`#include <>`), `.cpp` empty | **Mine to design and implement** |
| `inc/MimeTypes.hpp` | Extension -> `Content-Type` | Completely empty | Dependency; owner to agree (README gives to Parser) |
| `inc/ErrorPages.hpp` | Default/custom error HTML | Completely empty | Dependency; owner to agree |
| `src/main.cpp` | Entry point / wiring | Empty | Not mine (Network Core) |
| `src/network/` | Sockets + event loop + CGI pipe I/O | Empty placeholder | Not mine (ombilica) |
| `src/http/` | HTTP request parser | Empty placeholder | Not mine (Anshuval) |
| `src/response/` | Response code area | Empty placeholder | **My area** |
| `conf/default.conf` | Example config | Exists | Reference |
| `src/config/README.md` | Parser learning links | Exists | Reference |

There is still **no Makefile, no `www/` directory, and no tests**.

### Important new header changes from `main` (commit `1386a1a`)

1. `HttpRequest.hpp` now has `_keepAlive` and `bool isKeepAlive() const;` marked `-> olmatske, ombilica`.
2. `LocationConfig.hpp` now has:
   - `std::size_t _clientMaxBodySize;`
   - `bool _hasClientMaxBodySize;`
   - `setClientMaxBodySize(size_t)`
   - `getClientMaxBodySize()`
   - `hasClientMaxBodySize()`

This allows a location to override `client_max_body_size`; if `hasClientMaxBodySize()` is false, the handler/parser must fall back to `ServerConfig::getClientMaxBodySize()`.

**Problem:** `src/config/LocationConfig.cpp` has not been updated for these fields. Its constructors, copy constructor, assignment operator, and the new setter/getters are missing, and the existing stub functions still have no returns. This must be fixed before anything using `LocationConfig` can work.

---

## 3. The classes one by one

### `Config` — the whole config file

Owns `std::vector<ServerConfig> _servers`. `parse(filePath)` is the parser teammate's job. `getServers()` is used by Network Core to create listening sockets.

I need `matchServer(listenHost, listenPort, serverName)` — **mine**:

- Given the listening socket the client came through (host + port) and the request's `Host` header, return the right `server { }`.
- Match `server_name` case-insensitively; strip `:port` from the `Host` header.
- Fallback: first server matching the listen host/port (default server).
- Needed for virtual hosts: multiple `server` blocks on one port with different `server_name`.

### `ServerConfig` — one `server { }` block

- `_listenHost`, `_listenPort` — Network Core uses these for listening sockets; I use them for server selection.
- `_serverNames` — matched against `Host`.
- `_clientMaxBodySize` — server-level body limit (fallback when the location has no override).
- `_errorPages` — `map<status, filePath>` for custom error bodies.
- `_locations` — route table.

I need:

- `matchLocation(path)` — **mine**: choose the `LocationConfig` with the longest matching `_location` prefix.
- `getErrorPage(status)` — **mine**: return configured error file path, or `""`.
- `getLocations()`, `getServerNames()`, `getClientMaxBodySize()`.

### `LocationConfig` — one `location { }` block

Per-route rulebook:

- `_location` — URL prefix, e.g. `/uploads`.
- `_root` — filesystem directory for this URL prefix.
- `_index` — files to try for directory requests.
- `_allowedMethods` — whitelist; anything else -> `405`.
- `_autoindex` — generate directory listing when no index exists.
- `_returnCode` + `_returnPage` — redirect, e.g. `301 /new-page`.
- `_uploadStore` — POST destination.
- `_cgi` — extension -> interpreter path (`.py` -> `/usr/bin/python3`). **Now in my scope.**
- `_clientMaxBodySize` + `_hasClientMaxBodySize` — optional per-location body limit override.

I need these predicates/getters:

- `getLocation`, `getRoot`, `getIndex`, `getAllowedMethods`, `getAutoindex`, `getReturnCode`, `getReturnPage`, `getUploadStore`, `getCgi`, `getClientMaxBodySize`.
- `isMethodAllowed(method)` — `_allowedMethods.count(method) > 0`.
- `hasReturnCode()` — `_returnCode != 0`.
- `hasUploadStore()` — already implemented.
- `hasClientMaxBodySize()` — returns `_hasClientMaxBodySize`.
- `isCgi(extension)` / `getCgiPath(extension)` — map lookup; used for CGI detection.

Current `LocationConfig.cpp` status:

- Constructors, assignment, simple setters/getters exist but **do not initialize/copy `_clientMaxBodySize` or `_hasClientMaxBodySize`**.
- `setClientMaxBodySize`, `getClientMaxBodySize`, `hasClientMaxBodySize` are **not defined**.
- `addIndex`, `addAllowedMethods`, `setCgi` are empty.
- `isMethodAllowed`, `hasReturnCode`, `isCgi`, `getCgiPath` have **no return statement** — undefined behavior and `-Werror` failure.

### `HttpRequest` — one parsed request

The parser fills it; I only read it. Getters I need:

- `getMethod()` — dispatch: `GET` / `POST` / `DELETE` / unknown.
- `getPath()` — decoded path for routing and filesystem lookup (confirm exact semantics with Parser).
- `getRawPath()` — original target for `Location` headers / redirects / links (confirm semantics).
- `getQueryString()` — CGI `QUERY_STRING`, redirects, autoindex links if needed.
- `getHttpVersion()` — response / CGI `SERVER_PROTOCOL`.
- `getHeader("Host")`, `getHeader("Content-Type")`, `getHeader("Connection")`.
- `getBody()` — raw/dechunked body for POST and CGI stdin.
- `getUploadedFiles()` — parsed multipart files.
- `isKeepAlive()` — parser's keep-alive decision; Handler may override (e.g. force close on error).

Parser methods (`appendData`, `reset`, `isComplete`, `hasError`, `getErrorCode`) are **not mine**.

### `UploadedFile` — one multipart file

- `fieldName` — form field name (`file` in `curl -F "file=@x.txt"`).
- `fileName` — client's original filename.
- `contentType` — part MIME type.
- `data` — actual file bytes.

Never trust `fileName`: strip directories, reject `.` / `..`, join with `upload_store`, never let it escape.

### `HttpResponse` — one outgoing response (mine)

`inc/HttpResponse.hpp` currently contains ASCII art and `#include <>` — it does not compile. Replace it with a real class. Keep it a dumb data object; routing/file logic goes in `ResponseBuilder`.

Suggested interface:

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

`serialize()` must produce exactly:

```text
HTTP/1.1 200 OK\r\n
Content-Type: text/html\r\n
Content-Length: 5\r\n
\r\n
hello
```

Rules:

- Every header line ends with `\r\n`; blank line is also `\r\n`.
- Add `Content-Length` automatically from body unless already set.
- No body for `204` and `304` (and `HEAD` responses if supported).
- Reason phrases: `OK`, `Created`, `No Content`, `Moved Permanently`, `Found`, `Bad Request`, `Forbidden`, `Not Found`, `Method Not Allowed`, `Request Timeout`, `Payload Too Large`, `Request Header Fields Too Large`, `Internal Server Error`, `Not Implemented`, `Bad Gateway`, `Gateway Timeout`, `HTTP Version Not Supported`.
- Body is binary-safe (`std::string`, not C strings).
- `serialize()` is the full buffer Network Core sends.

### `MimeTypes` and `ErrorPages` — missing dependencies

Both headers are empty. `README.md` assigns them to Anshuval (Parser / utilities), but confirm.

- `MimeTypes`: extension -> `Content-Type`, fallback `application/octet-stream`. Suggested: `static std::string getMimeType(const std::string& path);`
- `ErrorPages`: built-in HTML bodies for at least `400, 403, 404, 405, 408, 413, 431, 500, 501, 502, 504, 505`, plus custom page loading if that is their API. Custom path lookup is `ServerConfig::getErrorPage(status)`; loading/default HTML is `ErrorPages`.

If they stay empty when I need them, write minimal versions myself — but agree with the team first to avoid duplicate definitions.

### `main.cpp`, `src/network/`, `src/http/`

Not mine:

- `main.cpp` + sockets + poll loop + CGI pipe I/O = Network Core (ombilica).
- Config tokenizer/parser + HTTP request parser + limits/keep-alive = Parser (Anshuval).

I need to agree on the integration calls in section 5.

---

## 4. Files I will own

```text
inc/HttpResponse.hpp                 (replace invalid header)
src/response/HttpResponse.cpp        (or keep/move existing src/HttpResponse.cpp — choose one, not both)
inc/ResponseBuilder.hpp              (new; shared contract with Network Core)
src/response/ResponseBuilder.cpp     (new)
inc/CgiJob.hpp                       (new; shared contract with Network Core, agree name)
src/response/CgiHandler.cpp          (new; CGI detection/env/fork/exec/output parsing)
tests/ or scratch/                   (response/routing unit tests)
www/                                 (test fixtures; coordinate with team)
```

`src/response/.gitkeep` marks my area. The existing `src/HttpResponse.cpp` is at repo root and empty; moving it to `src/response/` is cleaner, but tell the Makefile owner if you move it.

---

## 5. Interfaces and things to discuss

`workload.md` says interfaces should be agreed as header files in week 1. Treat that as the goal, not as a rule that you must design final structs from theory before writing any code. **You do not need final structs up front.** You need ownership rules and small, provisional call contracts that you are allowed to change after you prototype.

### 5.0 How to agree on an interface when nobody knows the details yet

Do not start by designing structs on paper. Start with behavior, examples, and tiny experiments:

1. **Agree on responsibilities and call moments in prose first.**
   - Example: "Network calls Handler only after Parser returns `COMPLETE`."
   - Example: "Handler returns serialized bytes plus one final keep-alive decision."
   - Example: "Network reports a CGI timeout; Handler builds the 504 body."
   - Example: "Network closes the pipe fds and calls `waitpid` for every CGI child."
   These rules are easier to agree on than field names and are the things that actually cause bugs.

2. **Write concrete examples, not abstract contracts.**
   - Example GET:
     ```text
     Parser -> Handler: method=GET, path=/index.html, headers={Host: localhost:8080}
     Handler -> Network: bytes="HTTP/1.1 200 OK\r\n...", keepAlive=true
     ```
   - Example CGI POST:
     ```text
     Handler -> Network: pid=1234, stdinFd=7, stdoutFd=8, body="a=b", context={POST,/cgi-bin/x.py,...}
     Network -> Handler: rawOutput="Content-Type: text/plain\r\n\r\nhello", waitStatus=0
     ```
   - Example timeout:
     ```text
     Network -> Handler: signal=CGI_TIMEOUT, context=...
     Handler -> Network: bytes="HTTP/1.1 504 Gateway Timeout\r\n...", keepAlive=false
     ```
   Examples expose missing data immediately and are much easier for beginners to reason about than a struct definition.

3. **Prototype the unknown part in a throwaway `scratch/` file (not in shared headers).**
   - For CGI: write a tiny standalone experiment that creates pipes, forks, runs a Python script, polls the pipe fds, reads output, and calls `waitpid`. Now you know what actually happens with EOF, partial reads, and exit status.
   - Network Core can run the same experiment from the poll-loop side. Compare notes and only then define the handoff.
   - Do not modify shared `.hpp` files for experiments.

4. **Only create a shared header when two modules are actually ready to call each other.**
   - Start with the smallest possible function signature and struct.
   - One person owns the header; changes are proposed in chat/PR and discussed.
   - Early headers are **drafts**, not immutable law. Refactor them when the code teaches you something. That is cheaper than guessing everything upfront.
   - The suggestions in section 5.2 (`ResponseResult`, `CgiJob`, `HandlerResult`, `ListenerInfo`) are sketches to react to, **not final designs**.

5. **Integrate in small vertical slices.**
   - First make one hardcoded/static GET work through Parser -> Handler -> Network.
   - Then add errors, POST, DELETE, and only then CGI.
   - The CGI interface does not need to be settled while you are still doing `HttpResponse` and routing helpers.
   - Most contract details become obvious as soon as a real request crosses two modules.

6. **A good 30–45 minute team exercise.**
   - Each person writes three bullets: *"I produce...", "I consume...", "I call you when..."*.
   - Draw the GET sequence and the CGI POST sequence once on a whiteboard.
   - Pick names for the two or three shared functions/structs needed by the next slice only.
   - Put remaining uncertainties in this file as questions; answer them when the code reaches that point.

Bottom line: agree on **who owns what, when calls happen, and what data must cross**. Let the exact C++ struct fields come from a small prototype and real integration, not from theory. The questions below are discussion prompts, not something you must fully answer before writing `HttpResponse` or routing helpers.

### 5.1 With Parser (Anshuval)

- [ ] **`HttpRequest` path semantics:** Is `getPath()` percent-decoded? Are `.`/`..` segments normalized? Is the query removed from `getPath()`? Does it preserve a trailing `/`? Is it always absolute (starts with `/`)? What exactly is `getRawPath()`?
- [ ] **Header semantics:** Does `getHeader()` ignore case? Are duplicate headers merged? Is `Host` returned with or without `:port`? Are `Connection`/`Content-Type` accessible reliably?
- [ ] **Body semantics:** Is `getBody()` binary-safe and dechunked? Does the parser populate `getUploadedFiles()` for multipart, or does Handler need to parse multipart? Are uploaded filenames raw or sanitized? Multiple files? Malformed multipart -> 400?
- [ ] **Keep-alive:** `isKeepAlive()` is now in `HttpRequest.hpp`; confirm exact rules for HTTP/1.0 vs HTTP/1.1 and `Connection: close` / `keep-alive`. Confirm Handler may override it (e.g. close after an error).
- [ ] **Per-location body limit handoff:** `LocationConfig` now has `_clientMaxBodySize` + `_hasClientMaxBodySize`; effective limit is location override, else `ServerConfig::getClientMaxBodySize()`. How does Parser get the matched location's limit?
  - Workload says "Handler -> Parser: matched location's body limit".
  - Parser needs to parse the request line + headers first, then ask/match the location, then enforce the limit while reading the body.
  - What happens when headers and body arrive in the same `recv()` chunk? Does Parser pause after headers and return a "need body limit" state, or does Network ask Handler and then call `appendData` with the right `maxBodySize`?
  - What does `maxBodySize == 0` mean in `appendData` — unlimited or zero bytes allowed? Define it.
  - **Immediate fix needed:** `LocationConfig.cpp` must initialize/copy/store the new body-size fields and define `set/get/hasClientMaxBodySize`; confirm whether Anshuval's parser calls the setter and whether I finish the getters/predicates.
- [ ] **Parser error codes:** Which codes does Parser set? README mentions 400, 413, 414, 501; workload mentions 413 and 431. Confirm exact set and priority (e.g. bad request line vs body too large). Handler builds the error response from `getErrorCode()` (or `appendData` return). What request fields are valid after an error? How do Network/Handler choose the `ServerConfig` for the error page if `Host` was never parsed (default server for listener)?
- [ ] **Keep HTTP decisions out of Parser:** Parser only decides syntax/limits/keep-alive. It should not decide 404/405/403/301/redirect/route. 501 for unsupported HTTP version vs unknown method: agree which side decides.
- [ ] **Config defaults and inheritance:** What happens if a location omits `root`, `index`, `allowed_methods`, `autoindex`, `client_max_body_size`, `upload_store`? Does the parser fill defaults, or do I treat empty as something? Define `autoindex` default, default index, default allowed methods, default body size.
- [ ] **`error_page` paths:** Config stores e.g. `./www/404.html`. Relative to what — repository root or process cwd? Are multiple status codes allowed? Status -> path map behavior.
- [ ] **`return`:** Which codes are valid (301/302 only, or 307/308)? Can `_returnPage` be a full URL or local path? `hasReturnCode()` should be `code != 0`; confirm.
- [ ] **`cgi` map:** Are keys stored as `.py` or `py`? Case-sensitive? Is the value just the interpreter path? What does `getCgiPath` return when absent (empty string)? How are multiple extensions handled? Confirm `isCgi`/`getCgiPath` implementation.
- [ ] **`server_name` / listen:** Multiple server blocks on the same host:port; `Host` without port vs with port; case-insensitive matching; wildcard names if any. `listen 0.0.0.0` matching during `Config::matchServer`.
- [ ] **MimeTypes / ErrorPages:** Who implements them, and what is the exact API/signature? If Anshuval owns them, get the header contract early so I can compile against it.
- [ ] **Test fixtures:** Ask Parser for raw request fixtures + expected parsed fields: simple GET, POST `Content-Length`, chunked POST, multipart upload, malformed request, too-large body, keep-alive vs close. I will provide expected response strings/status codes.

### 5.2 With Network Core (ombilica)

- [ ] **Handler entry point and result types:** Agree exact header(s) and signatures. Suggested:
  ```cpp
  struct ResponseResult
  {
      std::string bytes;      // complete serialized HTTP response
      bool        keepAlive;  // Network uses this to keep or close the connection
  };

  struct CgiJob
  {
      pid_t       pid;
      int         stdinFd;    // parent writes request body to child stdin
      int         stdoutFd;   // parent reads CGI output from child stdout
      std::string requestBody;
      // plus a copy/context of the request + matched server/location needed
      // to build the final response after CGI finishes
  };

  struct HandlerResult
  {
      bool         isCgi = false;
      ResponseResult response; // valid when !isCgi
      CgiJob       cgi;        // valid when isCgi
  };
  ```
  - `ResponseBuilder` entry point suggestion:
    ```cpp
    class ResponseBuilder
    {
    public:
        explicit ResponseBuilder(const Config& config);
        HandlerResult build(const HttpRequest& request, const ListenerInfo& listener) const;
        ResponseResult buildError(int status, const ListenerInfo& listener, bool keepAlive) const;
        ResponseResult buildCgiResponse(const CgiContext& context,
                                        const std::string& rawOutput,
                                        int waitStatus) const;
    };
    ```
  - Agree exact names; these are proposals, not final.
- [ ] **Listener identity:** How does Network tell Handler which listening socket accepted the client?
  - Options: `(listenHost, listenPort)`, listener index/fd, or a `ListenerInfo { std::string host; int port; }`.
  - Handler needs host/port for `Config::matchServer(host, port, Host)`; raw `fd` is not enough unless mapped.
  - Who owns the parsed `Config` object, and how does Handler get a `const Config&`? It must outlive all connections/CGI jobs.
  - `0.0.0.0` bind vs actual local address: define how `matchServer` matches.
- [ ] **Handler call timing / buffers:** Network feeds raw bytes to Parser, and calls Handler only when `COMPLETE`. On `ERROR`, Network asks Handler for the error response (or Handler gets partial request + error code). On keep-alive, Network resets `HttpRequest` for the next request; what about leftover bytes already in `_incomingBuffer` (pipelining)? Define parser/network behavior.
- [ ] **Keep-alive and `Connection` header ownership:** Recommend Handler sets `Connection: keep-alive` or `Connection: close` in the response bytes consistent with the returned `keepAlive` flag; Network uses the flag to close/keep and must not add a conflicting header. Confirm. On errors/timeouts Handler returns `keepAlive=false`; Network closes after sending.
- [ ] **Error responses and timeouts:**
  - Network detects client read timeout, idle timeout, client disconnect, `POLLERR`/`POLLHUP`.
  - Workload says Network triggers 408/504 and Handler builds the response. Keep Network as HTTP-agnostic as possible: Network reports "client timeout" / "CGI timeout" status code or event; Handler maps to 408/504 body/headers.
  - How does Handler get `ServerConfig`/custom error page context for 408 before a request `Host` header exists? Recommended: default server for the listener.
  - On client disconnect, no response is needed; Network just cleans up and kills any CGI child.
- [ ] **CGI job handoff (most important):**
  - **Who creates/closes pipe ends?** Handler creates both pipes, forks, closes unused ends in parent, returns the parent ends (`stdinFd`, `stdoutFd`) and `pid`. Network closes them when done. Confirm.
  - **Non-blocking pipes:** Workload says Network Core sets `O_NONBLOCK` via `fcntl` for sockets and CGI pipes. Confirm Network applies it immediately to `stdinFd`/`stdoutFd` before adding to poll; Handler leaves them blocking or Network does it.
  - **Request body:** Network writes `requestBody` non-blocking to `stdinFd` and closes it when done. If body is empty, close `stdinFd` immediately. Handle `EPIPE`/child exit gracefully.
  - **CGI output:** Network reads `stdoutFd` non-blocking until EOF, buffers raw bytes, then calls Handler's `buildCgiResponse(context, rawOutput, waitStatus)`. Agree a maximum output size (if any) and what happens if exceeded (`502`/`500`).
  - **Process reaping / zombies:** Network must call `waitpid` for every CGI child — normal EOF, timeout, client disconnect, write error. Confirm normal-exit reaping is Network's job (workload explicitly says kill+waitpid on timeout/disconnect; make normal exit explicit too). Handler only forks/execs.
  - **Timeout:** Who owns the timeout duration/start time? Network detects timeout; Handler builds 504 error response. Does Network kill + close + `waitpid` before calling Handler for 504? Confirm.
  - **Client disconnect during CGI:** Network detects via client fd `POLLHUP`/`POLLERR`, kills child, closes pipes, calls `waitpid`, cleans up; no response to a dead client. Must not leak fds or zombies.
  - **Exec failure:** Child `execve` failure should `_exit(127)` (or similar). Network passes exit status/wait status to Handler; Handler maps missing output/exec failure/malformed CGI headers to `502 Bad Gateway`.
  - **FD inheritance:** Network should set `FD_CLOEXEC` on listening/client sockets (or Handler/child closes them) so a CGI child does not inherit server sockets. Agree who ensures this.
  - **Context lifetime:** `CgiJob`/`CgiContext` needs enough copied request info (method, path, query, protocol, keepAlive, matched config/location) to build the final response after `HttpRequest` might be reset/reused. Prefer a value copy/struct over raw pointers into per-connection state; config pointers are stable if `Config` outlives everything. Agree.
  - **Signals:** Network ignores `SIGPIPE`; in the CGI child, decide whether to restore default signal dispositions before `execve` (the CGI script should behave normally). Agree who does this (Handler in child setup).
  - **CGI environment:** Handler builds env vars (`REQUEST_METHOD`, `QUERY_STRING`, `CONTENT_LENGTH`, `CONTENT_TYPE`, `SCRIPT_NAME`, `SCRIPT_FILENAME`, `PATH_INFO`, `SERVER_PROTOCOL`, `SERVER_PORT`, `SERVER_NAME`, `GATEWAY_INTERFACE=CGI/1.1`, etc.) and working directory. Does Network need to pass the client's remote address for `REMOTE_ADDR`? If not required, say so. Confirm exact expected env vars from subject/tests.
- [ ] **Response size / streaming:** Workload says Handler returns the finished response as one byte buffer. I will read static files fully into memory and return the complete serialized response. Confirm that is acceptable (no streaming interface expected) and whether file size needs a limit.
- [ ] **Handler blocking risk:** Handler does synchronous file reads and `fork`/`execve` setup in the event loop. Confirm this is acceptable for the subject; CGI pipe I/O is the only long-running I/O and stays non-blocking in Network. Keep handler file reads reasonable.
- [ ] **Testing:** Ask Network for a minimal driver/harness to test Handler without full sockets (or use shared `curl`/`nc` scripts after integration). Integration/testing is shared 15–20%; agree who writes stress/edge-case scripts (`siege`, `nc`, `curl`, nginx comparison) per `workload.md`.

### 5.3 Three-way questions (Parser + Network + Handler)

- [ ] **Body-limit lookup flow:** settle the exact call sequence for per-location `client_max_body_size` before anyone implements it. A concrete proposal:
  1. Parser parses request line + headers from incoming bytes.
  2. Parser exposes a `HEADERS_READY` state / partial request (method, raw/decoded path, Host) and stops before enforcing body size.
  3. Network calls Handler with the partial request + listener identity to obtain `getMaxBodySize()` (`LocationConfig` override if `hasClientMaxBodySize()`, else `ServerConfig` limit).
  4. Network gives that limit to Parser, which continues body parsing and returns `413` if exceeded.
  - Alternative simpler approach: Parser parses headers and body but checks body against a callback/function from Handler; or body limit stays server-level only if per-location is too complex. Decide as a team.
- [ ] **Keep-alive decision chain:** Parser computes initial `isKeepAlive()`; Handler may force close on error/timeout; Handler returns final `keepAlive` + matching `Connection` header; Network obeys it. Confirm all three agree.
- [ ] **Error ownership:** Parser error codes (`getErrorCode`) → Network calls Handler's `buildError(status, listener, keepAlive=false)` → Network sends and closes. Confirm who chooses default server when Host is unavailable, and who closes on 408/431/413/505.
- [ ] **Config lifetime/ownership:** `main` (Network) parses `Config` once; Network and Handler share a `const Config&` for the server lifetime. Handler is constructed with the Config reference (or receives it per call). Confirm.
- [ ] **CGI timeout/error codes:** Network signals timeout; Handler builds 504; exec failure/malformed CGI output → 502; internal handler failure → 500. Confirm no HTTP status logic leaks into Network.
- [ ] **Subject rules:** confirm subject version rules (single `poll`, no `read`/`write` without poll readiness, no `errno` checks after read/write). Handler must never violate them; Network owns poll readiness for all fds including CGI pipes.
- [ ] **Integration plan:** agree a joint integration/testing phase and evaluation-prep checklist; both `workload.md` and the subject expect this.

---

## 6. Roadmap

### Phase 0 — Sync, fix compile blockers, freeze contracts (1 day)

- [ ] Read `workload.md` + subject; confirm **CGI is back in Request Handler scope**.
- [ ] Check with Parser/Network that the split in this file matches their understanding.
- [ ] Fix `src/config/LocationConfig.cpp`:
  - initialize `_clientMaxBodySize` / `_hasClientMaxBodySize` in all constructors;
  - copy/assign them in copy ctor/assignment operator;
  - implement `setClientMaxBodySize`, `getClientMaxBodySize`, `hasClientMaxBodySize`;
  - implement `addIndex`, `addAllowedMethods`, `setCgi`, `isMethodAllowed`, `hasReturnCode`, `isCgi`, `getCgiPath`;
  - remove missing-return UB.
- [ ] Replace invalid `inc/HttpResponse.hpp` with a real header (include guard, includes, class).
- [ ] Ask the interface questions in section 5; write down agreed answers and update shared headers.
- [ ] Agree C++17 flags (`-std=c++17 -Wall -Wextra -Werror` or team variant) and who writes the Makefile.

**Done when:** all current `.cpp` files compile with agreed flags and section 5 has agreed answers.

### Phase 1 — `HttpResponse` data + serializer (1 day)

- [ ] Implement status code + reason phrase table/function.
- [ ] Implement header storage (case-insensitive lookup or canonical policy).
- [ ] Implement `setBody`/`getBody`.
- [ ] Implement `serialize()` with CRLF, blank line, automatic `Content-Length`.
- [ ] Implement `reset()` for keep-alive reuse.
- [ ] Write scratch tests with exact expected output for 200, 204, 301, 404, 500; binary and empty bodies.
- [ ] Compile directly without waiting for Makefile:
  ```sh
  c++ -std=c++17 -Wall -Wextra -Werror -Iinc \
      src/response/HttpResponse.cpp scratch/http_response_test.cpp \
      -o /tmp/http_response_test
  /tmp/http_response_test
  ```

**Done when:** exact-string serialization tests pass under `-Wall -Wextra -Werror`.

### Phase 2 — Routing helpers + config predicates (1–2 days)

- [ ] Finish `LocationConfig` getters/predicates from Phase 0.
- [ ] Implement `ServerConfig::matchLocation(path)`:
  - iterate `_locations`;
  - keep longest `_location` that is a prefix of `path`;
  - return `nullptr` if none;
  - document boundary behavior (`/uploads` vs `/uploadsX`, trailing `/`).
- [ ] Implement `ServerConfig::getErrorPage(status)`.
- [ ] Implement `Config::matchServer(host, port, serverName)`:
  - match listen host/port (handle `0.0.0.0` / wildcard);
  - match `server_name` case-insensitively;
  - strip `:port` from `Host`;
  - fallback first server on that port;
  - return `nullptr` if none.
- [ ] Write scratch tests with manually built `ServerConfig`/`LocationConfig`/`Config` objects (setters are public; no parser needed).
- [ ] Test per-location body-limit helpers: `hasClientMaxBodySize()` fallback logic.

**Done when:** tests pass for `/`, `/uploads`, `/uploads/sub`, `/old-page`, unknown path, two servers on different names, and body-limit override/fallback.

### Phase 3 — `ResponseBuilder` skeleton + error/redirect responses (1–2 days)

- [ ] Create `inc/ResponseBuilder.hpp` / `src/response/ResponseBuilder.cpp` using the contracts agreed in section 5.
- [ ] Entry point: `build(const HttpRequest&, const ListenerInfo&)` -> `HandlerResult` (or agreed shape).
- [ ] Error helper: `buildError(status, listener, keepAlive=false)`.
- [ ] Dispatch order:
  1. match location (`matchLocation`);
  2. if `hasReturnCode()` -> redirect (`301`/`302`, `Location` header);
  3. if method not allowed -> `405` + `Allow` header;
  4. switch on method -> GET / POST / DELETE / CGI;
  5. unknown/unimplemented -> `501`;
  6. no location matched -> `404`.
- [ ] Built-in error HTML fallback for all supported statuses, including 408/431/502/504; custom error page via `ServerConfig::getErrorPage()`.
- [ ] Make sure errors force `keepAlive=false`/`Connection: close` unless team decides otherwise.
- [ ] Tests with a real `HttpRequest` once Parser exists, or a minimal agreed test construction path.

**Done when:** 404, 405, 301/302, 500/501/502/504 responses are correct and serialized.

### Phase 4 — GET + static files (2 days)

- [ ] Resolve `root + request path` to a filesystem path.
- [ ] Reject path traversal (`..`, percent-encoded variants, null bytes, absolute escapes) with `403`/`400`.
- [ ] `stat`/`std::filesystem` target:
  - missing -> `404`;
  - permission -> `403`;
  - regular file -> read binary;
  - directory -> Phase 5.
- [ ] Read files in binary mode into `std::string`.
- [ ] `Content-Type` from `MimeTypes`; fallback `application/octet-stream`.
- [ ] Set `Content-Length`; return `200`.
- [ ] Create small `www/` fixture tree: `index.html`, `404.html`, `dir/file.txt`, `uploads/`, `cgi-bin/`.

**Done when:** `curl -i` returns exact bytes and sensible headers for existing, missing, forbidden, and binary files.

### Phase 5 — Directories, index files, autoindex, custom error pages (2 days)

- [ ] Directory target without trailing `/`: `301` to path + `/` (keep query if reasonable).
- [ ] Directory with trailing `/`: try each `_index` file in order.
- [ ] No index + `_autoindex` on: generate HTML listing (escape names, URL-encode links, directories with `/`, parent `../` except root, sorted).
- [ ] No index + autoindex off: `403`.
- [ ] Custom error page loading/fallback; avoid recursion if error page missing.
- [ ] Test with `curl` for `/`, `/dir/`, `/uploads/`, `/old-page`, missing paths.

**Done when:** directory/index/autoindex/redirect/error-page behavior matches config.

### Phase 6 — POST / uploads (2 days)

- [ ] Enforce `allowed_methods` -> `405`.
- [ ] Check `upload_store` exists -> otherwise `403` (or agreed code).
- [ ] If `getUploadedFiles()` non-empty:
  - sanitize `fileName` to basename; reject empty, `.`, `..`, `/`, `\`;
  - join with `upload_store`;
  - write `data` in binary mode;
  - return `201` (or agreed code) + `Location` header;
  - handle multiple files.
- [ ] No uploaded files: use agreed behavior (raw body save vs `400`).
- [ ] Write failure -> `500`; verify oversized body -> `413` from Parser.
- [ ] Test: `curl -F 'file=@test.txt' http://127.0.0.1:8080/uploads/`.

**Done when:** uploaded file exists with identical bytes and response is valid 2xx.

### Phase 7 — DELETE (1 day)

- [ ] Resolve path like GET.
- [ ] Missing -> `404`; directory/permission -> `403`.
- [ ] Regular file -> `unlink`, return `204` (or agreed code) with no body.
- [ ] Verify file gone and path traversal impossible.
- [ ] Test `curl -X DELETE`.

**Done when:** deleting uploads works; missing file/directory behave as agreed.

### Phase 8 — CGI (3–5 days; coordinate with Network)

- [ ] Detect CGI by extension using `LocationConfig::isCgi(ext)` / `getCgiPath(ext)` after path resolution.
- [ ] Enforce location method rules (`GET`/`POST`) and resolve script path; determine `SCRIPT_NAME` / `SCRIPT_FILENAME` / `PATH_INFO` / `QUERY_STRING`.
- [ ] Build CGI environment variables (`REQUEST_METHOD`, `QUERY_STRING`, `CONTENT_LENGTH`, `CONTENT_TYPE`, `SCRIPT_NAME`, `SCRIPT_FILENAME`, `PATH_INFO`, `SERVER_PROTOCOL`, `SERVER_PORT`, `SERVER_NAME`, `GATEWAY_INTERFACE`, plus `REMOTE_ADDR` if agreed).
- [ ] Create pipes, `fork`, `dup2`, `chdir`/script directory as agreed, `execve` interpreter with script path/args, close unused fds, `_exit` on failure.
- [ ] Return `CgiJob` (pid, stdin/stdout fds, request body, response context) to Network; Network does all pipe I/O in poll loop.
- [ ] Handle returned raw output in `buildCgiResponse`:
  - split headers/body at `\r\n\r\n`;
  - parse `Status:` (default `200 OK`), `Content-Type`, `Location`, other headers;
  - create `HttpResponse` with body and `Content-Length`;
  - malformed output / exec failure -> `502`;
  - timeout -> `504` via agreed timeout flow.
- [ ] Coordinate: `waitpid`/kill/no zombies, close pipe ends, `O_NONBLOCK`, `FD_CLOEXEC`, client disconnect cleanup, signal handling.
- [ ] Test GET CGI, POST CGI with body, query string, script error/exit 127, timeout, malformed headers, client disconnect (check no zombies/fd leaks).

**Done when:** CGI GET/POST works end-to-end, timeout yields 504, malformed/exec failure yields 502, and no zombie processes or leaked fds remain.

### Phase 9 — Integration + hardening (shared, 2–3 days)

- [ ] Wire `ResponseBuilder` into Network Core's poll loop and confirm all section 5 contracts in practice.
- [ ] Parser errors -> Handler error responses; 408/504 timeout responses; keep-alive/close headers consistent.
- [ ] Test path traversal: `../`, `%2e%2e`, `..%2f`, absolute paths, null bytes.
- [ ] Test large/binary/empty files, files without extensions, missing `www` files.
- [ ] Test unknown methods (`PUT`, `PATCH`, `OPTIONS`), HTTP/1.0, missing `Host`.
- [ ] Run valgrind/AddressSanitizer; check fd leaks and CGI zombies.
- [ ] Run `curl`, browser, `siege`; compare edge cases with nginx if useful.
- [ ] Update docs/README if split changed; prepare evaluation checklist.

**Done when:** end-to-end team checklist passes and my paths are leak-free.

---

## 7. First baby steps (start here)

1. **Read the subject and `workload.md`**; confirm with the team that CGI is indeed yours (both README + workload say yes). Write down the mandatory status codes/methods.
2. **Fix `src/config/LocationConfig.cpp` first** — it is the most immediate compile/UB blocker:
   - new body-limit fields are missing from constructors/copy/assignment and setter/getters are undefined;
   - stubs have no returns.
   This is small and unblocks everything.
3. **Fix `inc/HttpResponse.hpp`** (invalid `#include <>`) and implement `HttpResponse` + `serialize()`.
4. **Write the scratch test** from Phase 1 and compare exact output bytes.
5. **Implement routing helpers** (`ServerConfig::matchLocation`, `Config::matchServer`, `ServerConfig::getErrorPage`) and test manually — no Parser required.
6. **Have the interface meeting with Parser and Network** using section 5:
   - exact `HttpRequest` path/header/multipart semantics;
   - per-location body-limit handoff flow;
   - keep-alive and `Connection` header ownership;
   - `ResponseBuilder` / `CgiJob` / listener-identity structs;
   - CGI handoff, timeout/504, kill/waitpid/no-zombie rules.
   Put the agreed contracts into headers before implementation.
7. **Only then** create `ResponseBuilder` and do Phase 3 + GET/static (Phase 4/5), then POST, DELETE, CGI (Phase 8).
8. **Commit small and merge often**; don't wait for the whole pipeline to exist before testing your modules.

Do not try to build the whole pipeline at once. Phases 0–2 need nothing from your teammates except answers to the contract questions.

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
curl -i http://127.0.0.1:8080/cgi-bin/hello.py
curl -i "http://127.0.0.1:8080/cgi-bin/echo.py?name=x"
curl -i -X POST -d 'a=b' http://127.0.0.1:8080/cgi-bin/echo.py
```
