#pragma once

// RpcServer — engine remote-control endpoint (Phase 15, Slice 15.1).
//
// A JSON-RPC 2.0 server over loopback TCP, one JSON message per line
// (newline-delimited — compact JSON never contains a raw newline). It is how
// out-of-process tools drive the engine; the quat-mcp bridge (tools/quat-mcp)
// exposes it to language models over the Model Context Protocol.
//
// Threading: poll-driven like engine_net. The frame loop calls poll() once per
// frame on the main thread; it accepts connections, reads whatever arrived,
// runs the handlers inline (so they may touch the ECS freely) and flushes
// replies. No background thread touches engine state.
//
// Security (issue #56): the listener binds 127.0.0.1 only, and a session
// token is mandatory — listen() refuses an empty one. Every connection must
// open with `session.hello {"token": ...}`; any other first call, or a missing
// or wrong token, is answered "unauthorized" and the connection is closed.
// The first line that is not a JSON-RPC 2.0 request object (invalid JSON, a
// non-object, no "jsonrpc": "2.0" / string "method") is answered with an error
// and closes the connection; a line of an HTTP message (request line, status
// line or header) closes it at once with no reply, so a web page POSTing to
// the port can never reach its body. session_token.hpp generates tokens and
// publishes them for local tools.
//
// Slot squatting (issue #71): a connection that has not authenticated within
// RpcServerConfig::auth_timeout of being accepted is closed, and until it
// authenticates its unread input may not exceed max_unauthenticated_bytes
// (session.hello is a few hundred bytes), so idle or slow local processes
// cannot hold the client slots or buffer megabytes per slot.
//
// Methods are either synchronous (return a result or an RpcError) or deferred:
// a deferred handler receives a one-shot Responder it may complete on a later
// frame (e.g. a screenshot that resolves when the GPU readback lands). A
// Responder destroyed without replying answers "request dropped", so clients
// never hang; replies to clients that disconnected are discarded.

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "engine/core/error.hpp"

namespace engine::remote {

using Json = nlohmann::json;

// JSON-RPC error codes: the spec's reserved range plus engine-specific ones.
namespace rpc_code {
inline constexpr int parse_error      = -32700;
inline constexpr int invalid_request  = -32600;
inline constexpr int method_not_found = -32601;
inline constexpr int invalid_params   = -32602;
inline constexpr int internal_error   = -32603;
inline constexpr int unauthorized     = -32001; // missing/wrong session token
inline constexpr int unavailable      = -32002; // not supported in this build / state
inline constexpr int not_found        = -32003; // a referenced entity/asset does not exist
inline constexpr int failed           = -32004; // the operation itself failed
} // namespace rpc_code

struct RpcError {
    int         code = rpc_code::internal_error;
    std::string message;
    Json        data; // optional structured detail (null = omitted)
};

[[nodiscard]] inline std::unexpected<RpcError> rpc_fail(int code, std::string message) {
    return std::unexpected(RpcError{code, std::move(message), nullptr});
}

using RpcResult = std::expected<Json, RpcError>;

class RpcServer;

// One-shot reply channel of a deferred request. Move-only; replying twice is
// ignored. Safe to outlive (or be moved across) the server.
class Responder {
public:
    Responder() = default;
    Responder(Responder&& other) noexcept;
    Responder& operator=(Responder&& other) noexcept;
    Responder(const Responder&) = delete;
    Responder& operator=(const Responder&) = delete;
    ~Responder();

    void reply(RpcResult result);
    [[nodiscard]] bool pending() const { return state_ != nullptr && !done_; }
    // False once the client that sent the request has disconnected (or the
    // server is gone): a long-running request can stop working for nobody.
    [[nodiscard]] bool client_connected() const;

private:
    friend class RpcServer;
    struct Target;
    Responder(std::shared_ptr<Target> state, std::uint32_t client, Json id);

    std::shared_ptr<Target> state_;
    std::uint32_t           client_ = 0;
    Json                    id_;
    bool                    done_ = false;
};

struct RpcServerConfig {
    std::uint16_t port = 7878;     // 0 = pick an ephemeral port (tests)
    std::string   token;           // required (listen() fails when empty)
    std::size_t   max_clients = 4;
    std::size_t   max_message_bytes = 16U << 20; // inbound line limit
    std::size_t   max_pending_output = 256U << 20; // per-client backlog before drop
    int           max_requests_per_poll = 512;    // bounds per-frame work
    // A connection must authenticate (session.hello) this soon after it is
    // accepted, or it is closed with an "unauthorized" error (issue #71).
    std::chrono::milliseconds auth_timeout{5000};
    // Inbound bytes an unauthenticated connection may have buffered; a longer
    // first line is refused and the connection closed.
    std::size_t   max_unauthenticated_bytes = 4096;
};

// Smallest unauthenticated-input allowance listen() accepts: room for a
// session.hello carrying the configured token plus this slack for the id,
// spacing and extra params a client may add.
inline constexpr std::size_t hello_slack_bytes = 256;

// listen() refuses a config that would drop or refuse every client (#445):
// an empty token, no client slots, no requests per poll, a non-positive
// auth_timeout, or an inbound limit (max_message_bytes or
// max_unauthenticated_bytes) too small for a session.hello with the token
// plus hello_slack_bytes.
[[nodiscard]] std::expected<void, core::Error> validate(const RpcServerConfig& config);

struct MethodInfo {
    std::string name;
    std::string summary;
    bool        deferred = false;
    // JSON Schemas of the parameters and the result (game-module methods,
    // G17.1); null when the method declares none. rpc.methods reports them.
    Json        params_schema = nullptr;
    Json        result_schema = nullptr;
};

class RpcServer {
public:
    using SyncHandler = std::function<RpcResult(const Json& params)>;
    using DeferredHandler = std::function<void(const Json& params, Responder responder)>;

    // Binds 127.0.0.1:<port> (non-blocking). Fails when config.token is
    // empty. The returned server already has the built-in methods
    // (session.hello, rpc.methods) registered.
    [[nodiscard]] static std::expected<RpcServer, core::Error> listen(RpcServerConfig config);

    // A server with no socket: methods can be registered and invoked through
    // call() (tests, in-process batching).
    RpcServer();
    RpcServer(RpcServer&&) noexcept;
    RpcServer& operator=(RpcServer&&) noexcept;
    RpcServer(const RpcServer&) = delete;
    RpcServer& operator=(const RpcServer&) = delete;
    ~RpcServer();

    [[nodiscard]] bool listening() const;
    [[nodiscard]] std::uint16_t port() const;
    [[nodiscard]] std::size_t client_count() const;

    // A hook around every synchronous method, whether it arrives over the
    // socket or through call(): `next()` runs the handler. The undo history
    // uses it to record what a method changed (E1.3). One filter; setting
    // another replaces it, and an empty one removes it.
    using CallFilter = std::function<RpcResult(const std::string& method, const Json& params,
                                               const std::function<RpcResult()>& next)>;
    void set_call_filter(CallFilter filter);

    void add_method(std::string name, std::string summary, SyncHandler handler);
    void add_deferred_method(std::string name, std::string summary, DeferredHandler handler);
    // Attaches JSON Schemas to a registered method (rpc.methods lists them);
    // false when no method has that name.
    bool set_method_schemas(const std::string& name, Json params_schema, Json result_schema);
    [[nodiscard]] std::vector<MethodInfo> methods() const;
    // Names registered a second time, in order. add_method /
    // add_deferred_method refuse a name that is already registered (the first
    // registration stays, an error is logged): modules are registered from
    // generated tables, so a clash is a bug, never an override.
    [[nodiscard]] std::span<const std::string> refused_methods() const;

    // Invoke a synchronous method in-process. Deferred methods are rejected
    // (`unavailable`) — they cannot complete inside a single call.
    [[nodiscard]] RpcResult call(const std::string& method, const Json& params);

    // Accept, read, dispatch, flush. Call once per frame on the main thread.
    void poll();

    struct Impl; // public name so Responder's target can refer to it

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace engine::remote
