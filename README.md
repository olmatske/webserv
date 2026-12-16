# webserv – Team Work Split

*Dec 11, 2026 · Klopper*

## Overview

The project splits into three roles of roughly one third each: **Network Core**, **Parser**, and **Request Handler**. The Network Core only moves bytes and knows nothing about HTTP; all HTTP logic lives with the Parser and the Handler.

| Role | Scope in one line | Estimated share |
| :--- | :--- | :--- |
| **Network Core** | Sockets, the single poll loop, connection state, buffers, timeouts, CGI pipe I/O | ~30–35 % |
| **Parser** | HTTP request parsing, config file parsing, limits, keep-alive flag | ~29–34 % |
| **Request Handler** | Server/location routing, GET/POST/DELETE, uploads, autoindex, error pages, CGI process + output, response building | ~30–36 % |

*Shares are rough estimates based on the typical structure of webserv, not measured. Integration and testing (about 15–20 % of total time) is shared work and is not included in these numbers.*

---

## Task Breakdown

| Area | Task | Owner | Notes |
| :--- | :--- | :--- | :--- |
| Setup | `socket`, `setsockopt(SO_REUSEADDR)`, `bind`, `listen` | Network Core | One listening socket per `host:port` from the config |
| Setup | Non-blocking fds via `fcntl(O_NONBLOCK)` | Network Core | Applies to sockets and CGI pipes |
| Event loop | Single `poll()` (or equivalent) for all I/O | Network Core | Subject: no read/write without poll readiness |
| Event loop | `accept` new clients, register in `pollfd` array | Network Core | Store which listening socket the client came through |
| Event loop | Switch `POLLIN` / `POLLOUT`, handle `POLLHUP` / `POLLERR` | Network Core | |
| Connection | Per-client state machine (`reading → processing → CGI → writing → close / keep-alive`) | Network Core | Core of the network part |
| Connection | Read/write buffers, partial reads and partial writes | Network Core | No assumption that one `recv` = one request |
| Connection | Client and CGI timeouts, closing connections, no fd leaks | Network Core | Triggers 408/504; Handler builds the response |
| Connection | Ignore `SIGPIPE` | Network Core | Otherwise a dropped client kills the server |
| CGI | CGI pipe fds in the poll loop: write body, read output, detect EOF | Network Core | Same mechanics as client sockets |
| CGI | Kill + `waitpid` on timeout or client disconnect | Network Core | No zombie processes |
| HTTP | Request line + headers parsing | Parser | |
| HTTP | Request completeness check (`\r\n\r\n`, `Content-Length`, `chunked`) | Parser | Returns: complete / need more / error |
| HTTP | Chunked transfer decoding | Parser | |
| HTTP | Body and header size limits (`413` / `431`) | Parser | Body limit depends on the matched location |
| HTTP | Keep-alive flag from `Connection` header + HTTP version | Parser | Handler may override (e.g. close on error) |
| Config | Config file tokenizer, parser, validation | Parser | Produces server → location data structure |
| Routing | Server selection by port + `Host` header | Handler | Default = first server for that port |
| Routing | Location matching (longest prefix wins) | Handler | Write as a testable function, e.g. `findLocation(server, uri)` |
| Methods | Allowed methods check (`405`) | Handler | |
| Methods | `GET`: static files, `index`, `autoindex` | Handler | |
| Methods | `POST`: file uploads | Handler | |
| Methods | `DELETE` | Handler | |
| Responses | Redirects (`return`) | Handler | |
| Responses | Error pages (default + custom from config) | Handler | Single place for all error responses |
| Responses | Serialize response to bytes (status line, headers, body) | Handler | Network Core only sends the finished buffer |
| CGI | Detect CGI by extension, build env vars (`REQUEST_METHOD`, `CONTENT_LENGTH`, `PATH_INFO`, …) | Handler | |
| CGI | `pipe`, `fork`, `dup2`, `execve`, working directory | Handler | Hands both pipe fds to the Network Core |
| CGI | Turn CGI output headers into an HTTP response | Handler | |

---

## Interfaces

These interfaces should be agreed as header files in week 1, before anyone writes implementation code.

| From → To | What is passed | Purpose |
| :--- | :--- | :--- |
| **Network Core → Parser** | Raw bytes received so far | Parser answers: complete / need more / error |
| **Parser → Handler** | Parsed request object | Method, URI, headers, body, keep-alive flag |
| **Handler → Parser** | Matched location's body limit | Parser enforces `client_max_body_size` per location |
| **Network Core → Handler** | Listening socket the client came through | Server selection together with `Host` header |
| **Handler → Network Core** | Finished response as a byte buffer + keep-alive decision | Network Core sends it and keeps or closes the connection |
| **Handler → Network Core** | CGI pipe fds + request body | Network Core runs the CGI I/O inside the poll loop |
| **Network Core → Handler** | Complete CGI output, or a timeout / error signal | Handler builds the response (or `502`/`504`) |

---

## CGI Flow

CGI is split by kind of work: the Handler owns process and HTTP logic, the Network Core owns all I/O on the pipes.

1. **Handler:** detects a CGI request by extension, builds the environment variables.
2. **Handler:** creates the pipes, `fork`, `dup2`, `execve`; hands both pipe fds and the request body to the Network Core.
3. **Network Core:** adds the pipe fds to the poll loop, writes the body non-blocking, reads the output in chunks.
4. **Network Core:** on EOF passes the complete output to the Handler; on timeout or client disconnect kills the process, closes the pipes and calls `waitpid`.
5. **Handler:** turns the CGI output headers into an HTTP response (or a `502`/`504` error page) and returns the byte buffer.
6. **Network Core:** sends the response to the client.

---

## Shared Work and Open Questions

Integration and testing belong to no single role and typically take 15–20 % of total time.

- [ ] Agree on interface header files in week 1
- [ ] Decide who writes the stress-test and edge-case scripts (`siege`, `nc`, `curl`, comparison with `nginx`)
- [ ] Confirm the subject version rules (single `poll`, no `errno` check after `read`/`write`)
- [ ] Decide how the body limit lookup works between Parser and Handler
- [ ] Plan a joint integration and evaluation-prep phase at the end
