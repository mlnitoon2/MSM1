package com.bigbluebubble.msm1;

import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;

public final class LocalAuthServer implements AutoCloseable {
    private final ServerSocket listener;
    private final Thread worker;
    private final File accountFile;
    private final String capability = random();
    private final Properties account = new Properties();
    private volatile boolean closed;
    private volatile Socket active;

    public LocalAuthServer(File directory) throws IOException {
        if (!directory.isDirectory() && !directory.mkdirs())
            throw new IOException("Cannot create local auth directory");
        accountFile = new File(directory, "account.properties");
        if (accountFile.isFile()) {
            try (InputStream in = new FileInputStream(accountFile)) {
                account.load(in);
            }
            for (String key : new String[] {"bbbId", "username", "password", "oudid"})
                if (!safe(account.getProperty(key)))
                    throw new IOException("Invalid saved local account");
        }
        listener = new ServerSocket();
        listener.bind(new InetSocketAddress("127.0.0.1", 0), 4);
        worker = new Thread(this::serve, "MSM1-LocalAuth");
        worker.setDaemon(true);
        worker.start();
    }

    private static String random() {
        return UUID.randomUUID().toString().replace("-", "");
    }

    private static boolean safe(String s) {
        return s != null && s.matches("[A-Za-z0-9_-]{1,128}");
    }

    private static boolean equal(String a, String b) {
        return a != null && b != null
            && MessageDigest.isEqual(
                a.getBytes(StandardCharsets.UTF_8), b.getBytes(StandardCharsets.UTF_8));
    }

    private static String line(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        for (int i = 0; i < 8192; i++) {
            int c = in.read();
            if (c < 0)
                throw new EOFException("Incomplete HTTP line");
            if (c == '\n')
                return new String(out.toByteArray(), StandardCharsets.US_ASCII)
                    .replaceFirst("\\r$", "");
            out.write(c);
        }
        throw new IOException("HTTP line too long");
    }

    private static Map<String, String> query(String target) throws IOException {
        Map<String, String> result = new HashMap<>();
        int q = target.indexOf('?');
        if (q < 0 || !target.substring(0, q).equals("/auth.php"))
            throw new IOException("Unsupported path");
        for (String field : target.substring(q + 1).split("&")) {
            String[] pair = field.split("=", 2);
            if (pair.length != 2)
                throw new IOException("Malformed query");
            String key = URLDecoder.decode(pair[0], "UTF-8");
            String value = URLDecoder.decode(pair[1], "UTF-8");
            if (result.put(key, value) != null)
                throw new IOException("Duplicate parameter");
        }
        return result;
    }

    private static String error(String message) {
        return "{\"ok\":false,\"error\":5,\"message\":\"" + message + "\"}";
    }

    private void persist() throws IOException {
        File temporary = new File(accountFile.getParentFile(), "account.tmp");
        try (FileOutputStream out = new FileOutputStream(temporary)) {
            account.store(out, "Local offline account; not a BBB account");
            out.getFD().sync();
        }
        // Same directory, same filesystem. File.renameTo is supported from Android API 1.
        if (!temporary.renameTo(accountFile))
            throw new IOException("Cannot save local account");
    }

    private String authenticate(Map<String, String> q) throws IOException {
        if (!"anon".equals(q.get("t")) || !safe(q.get("oudid"))
            || !"1.0.2".equals(q.get("client_version")))
            return error("Unsupported local auth request");
        boolean create = "1".equals(q.get("canon"));
        if (create) {
            if (account.isEmpty()) {
                account.setProperty("bbbId", "1");
                account.setProperty("username", "local_" + random());
                account.setProperty("password", random());
                account.setProperty("oudid", q.get("oudid"));
                try {
                    persist();
                } catch (IOException e) {
                    account.clear();
                    throw e;
                }
            }
            if (!equal(account.getProperty("oudid"), q.get("oudid")))
                return error("Local account belongs to another installation");
        } else if (account.isEmpty() || !equal(account.getProperty("oudid"), q.get("oudid"))
            || !equal(account.getProperty("username"), q.get("u"))
            || !equal(account.getProperty("password"), q.get("p"))) {
            return error("Login Failed");
        }
        return "{\"ok\":true,\"error\":0,\"message\":\"\",\"bbbId\":\""
            + account.getProperty("bbbId") + "\",\"sessId\":\"" + random() + "\",\"cmd\":\""
            + (create ? "canon" : "") + "\",\"username\":\"" + account.getProperty("username")
            + "\",\"password\":\"" + account.getProperty("password")
            + "\",\"friends\":[],\"serverIp\":\"127.0.0.1\"}";
    }

    private void serve() {
        while (!closed) {
            try (Socket socket = listener.accept()) {
                active = socket;
                if (closed)
                    break;
                socket.setSoTimeout(3000);
                InputStream in = new BufferedInputStream(socket.getInputStream());
                String[] request = line(in).split(" ");
                String token = null;
                boolean complete = false;
                for (int i = 0; i < 32; i++) {
                    String header = line(in);
                    if (header.isEmpty()) {
                        complete = true;
                        break;
                    }
                    int colon = header.indexOf(':');
                    if (colon > 0
                        && header.substring(0, colon).equalsIgnoreCase("X-MSM1-Local-Key"))
                        token = header.substring(colon + 1).trim();
                }
                if (!complete)
                    continue;
                String body;
                String status = "200 OK";
                if (!equal(capability, token)) {
                    status = "403 Forbidden";
                    body = error("Local client only");
                } else if (request.length != 3 || !"GET".equals(request[0])) {
                    status = "400 Bad Request";
                    body = error("Invalid HTTP request");
                } else {
                    try {
                        body = authenticate(query(request[1]));
                    } catch (IOException | IllegalArgumentException e) {
                        status = "400 Bad Request";
                        body = error("Invalid local auth request");
                    }
                }
                byte[] data = body.getBytes(StandardCharsets.UTF_8);
                OutputStream out = socket.getOutputStream();
                out.write(("HTTP/1.1 " + status + "\r\nContent-Type: application/json\r\n"
                    + "Content-Length: " + data.length + "\r\nConnection: close\r\n\r\n")
                              .getBytes(StandardCharsets.US_ASCII));
                out.write(data);
                out.flush();
            } catch (IOException ignored) {
                // Client disconnected, timed out, or shutdown closed the listener.
            } finally {
                active = null;
            }
        }
    }

    public String request(String parameters) throws IOException {
        if (parameters.indexOf('\r') >= 0 || parameters.indexOf('\n') >= 0)
            throw new IOException("Invalid request");
        try (Socket socket = new Socket()) {
            socket.connect(new InetSocketAddress("127.0.0.1", listener.getLocalPort()), 3000);
            socket.setSoTimeout(5000);
            OutputStream out = socket.getOutputStream();
            out.write(("GET /auth.php?" + parameters + " HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                + "X-MSM1-Local-Key: " + capability + "\r\nConnection: close\r\n\r\n")
                          .getBytes(StandardCharsets.US_ASCII));
            out.flush();
            InputStream in = new BufferedInputStream(socket.getInputStream());
            String status = line(in);
            int length = -1;
            for (int i = 0; i < 32; i++) {
                String header = line(in);
                if (header.isEmpty())
                    break;
                if (header.toLowerCase(Locale.ROOT).startsWith("content-length:"))
                    length = Integer.parseInt(header.substring(15).trim());
            }
            if (!status.startsWith("HTTP/1.1 200 ") || length < 0 || length > 16384)
                throw new IOException("Invalid local auth response");
            byte[] body = new byte[length];
            new DataInputStream(in).readFully(body);
            return new String(body, StandardCharsets.UTF_8);
        }
    }

    @Override
    public void close() {
        closed = true;
        try {
            listener.close();
        } catch (IOException ignored) {
        }
        Socket socket = active;
        if (socket != null)
            try {
                socket.close();
            } catch (IOException ignored) {
            }
    }
}
