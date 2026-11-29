import com.bigbluebubble.msm1.LocalAuthServer;
import java.io.File;
import java.nio.file.Files;
import java.util.regex.*;

public class LocalAuthTest {
    static void check(boolean ok) {
        if (!ok)
            throw new AssertionError("Local auth regression");
    }

    static String field(String json, String name) {
        Matcher m = Pattern.compile("\"" + name + "\":\"([^\"]*)\"").matcher(json);
        if (!m.find())
            throw new AssertionError("Missing " + name);
        return m.group(1);
    }

    public static void main(String[] args) throws Exception {
        File directory = Files.createTempDirectory("msm-auth-test").toFile();
        String common = "&t=anon&g=msm&lang=en&client_version=1.0.2&oudid=fixture";
        String user, pass, session;
        try (LocalAuthServer server = new LocalAuthServer(directory)) {
            String first = server.request("canon=1" + common);
            check(first.contains("\"ok\":true") && field(first, "cmd").equals("canon"));
            user = field(first, "username");
            pass = field(first, "password");
            session = field(first, "sessId");
            check(field(server.request("canon=1" + common), "username").equals(user));
            check(server.request("u=" + user + "&p=wrong" + common).contains("\"ok\":false"));
            check(server.request("canon=1" + common.replace("fixture", "other"))
                      .contains("\"ok\":false"));
            check(server.request("canon=1" + common.replace("t=anon", "t=fb"))
                      .contains("\"ok\":false"));
        }
        try (LocalAuthServer server = new LocalAuthServer(directory)) {
            String second = server.request("u=" + user + "&p=" + pass + common);
            check(second.contains("\"ok\":true") && field(second, "bbbId").equals("1"));
            check(!field(second, "sessId").equals(session));
        }
        new File(directory, "account.properties").delete();
        directory.delete();
        System.out.println("Local auth registration, rejection and restart passed");
    }
}
