cmake_minimum_required(VERSION 4.0)
project(TP_RESEAU C)

set(CMAKE_C_STANDARD 11)

add_executable(client client.c protocole.c)
add_executable(serveur server.c document.c protocole.c)

# le serveur cree un thread par client
find_package(Threads REQUIRED)
target_link_libraries(serveur Threads::Threads)
