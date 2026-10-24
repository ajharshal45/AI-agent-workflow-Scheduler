#ifndef SERVER_HPP
#define SERVER_HPP

#include <string>

// Starts the C++ HTTP server listening on host:port (default 127.0.0.1:8000)
void start_scheduler_server(const std::string& host = "127.0.0.1", int port = 8000);

#endif // SERVER_HPP
