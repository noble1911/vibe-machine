package io.github.noble1911.vibemachine;

import java.io.*;
import java.net.URL;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLException;

// Runs on the native song worker. Use Android's trust store and hostname checks.
public final class ShareHttp {
    private ShareHttp() {}

    public static int transfer(String url, String upload, String dest, int limit) {
        HttpsURLConnection c = null;
        try {
            c = (HttpsURLConnection) new URL(url).openConnection();
            c.setInstanceFollowRedirects(false);
            c.setConnectTimeout(10000);
            c.setReadTimeout(15000);
            c.setUseCaches(false);
            c.setRequestProperty("Accept-Encoding", "identity");
            long deadline = android.os.SystemClock.elapsedRealtime() + 120000;
            byte[] buf = new byte[16384];
            if (upload != null) {
                File file = new File(upload);
                c.setDoOutput(true);
                c.setRequestMethod("POST");
                c.setRequestProperty("Content-Type", "application/octet-stream");
                c.setFixedLengthStreamingMode(file.length());
                try (InputStream in = new FileInputStream(file); OutputStream out = c.getOutputStream()) {
                    for (int n; (n = in.read(buf)) != -1;) {
                        if (android.os.SystemClock.elapsedRealtime() > deadline) return 0;
                        out.write(buf, 0, n);
                    }
                }
            }
            int status = c.getResponseCode();
            if (status != 200 && status != 201) return status;
            try (InputStream in = c.getInputStream(); OutputStream out = new FileOutputStream(dest)) {
                for (int n; (n = in.read(buf)) != -1;) {
                    if (n > limit || android.os.SystemClock.elapsedRealtime() > deadline) return 0;
                    out.write(buf, 0, n);
                    limit -= n;
                }
            }
            return status;
        } catch (SSLException ex) {
            return -2;
        } catch (IOException | RuntimeException ex) {
            return 0;
        } finally {
            if (c != null) c.disconnect();
        }
    }
}
