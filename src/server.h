#ifndef SERVER_H
#define SERVER_H

/* Запускает HTTP-сервер и работает, пока не придет SIGINT или SIGTERM.
   token может быть NULL: тогда запросы к /api/convert получают ответ 401.
   Возвращает 0 при штатной остановке и 1, если сервер запустить не удалось. */
int server_run(const char *version, unsigned short port, const char *token,
               char default_delimiter);

#endif
