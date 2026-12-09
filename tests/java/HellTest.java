import java.lang.annotation.*;
import java.util.function.*;

public class HellTest {
    @Retention(RetentionPolicy.RUNTIME)
    public @interface HellTag {
        String value();
    }

    // Java 21 Record -> Record attribute + invokedynamic ObjectMethods.bootstrap
    public record Point(int x, long y, String tag) {}

    // Java 17+ Sealed -> PermittedSubclasses + NestHost/NestMembers + InnerClasses
    public sealed interface Shape permits Circle, Rect {
        double area();
    }

    public static final class Circle implements Shape {
        private final double r;
        public Circle(double r) { this.r = r; }
        @Override public double area() { return Math.PI * r * r; }
    }

    public static final class Rect implements Shape {
        private final double w, h;
        public Rect(double w, double h) { this.w = w; this.h = h; }
        @Override public double area() { return w * h; }
    }

    @HellTag("invokedynamic-hell")
    public static String testInvokeDynamic(String prefix, int num) {
        // Non-capturing lambda + method reference + capturing lambda + StringConcatFactory
        Function<String, String> upper = String::toUpperCase;
        BiFunction<Integer, Long, String> joiner = (a, b) -> prefix + ":" + upper.apply("ok") + "#" + (a + b + num);
        return joiner.apply(10, 20000000000L);
    }

    public static int testSwitches(int k) {
        int acc = 0;
        // tableswitch (dense)
        switch (k) {
            case 0: acc += 10; break;
            case 1: acc += 20; break;
            case 2: acc += 30; break;
            case 3: acc += 40; break;
            default: acc += 5; break;
        }
        // lookupswitch (sparse)
        switch (acc) {
            case 10: return 101;
            case 20: return 202;
            case 40: return 404;
            default: return 999;
        }
    }

    public static String testTryCatchAndWide(int x) {
        // wide iinc (+= 1000)
        x += 1000;
        StringBuilder sb = null;
        try {
            if (x > 500) {
                sb = new StringBuilder("OK:");
                sb.append(x);
            } else {
                throw new IllegalStateException("low");
            }
            if (x == -9999) {
                throw new ArithmeticException("never");
            }
            return sb.toString();
        } catch (IllegalStateException | ArithmeticException e) {
            return "CAUGHT:" + e.getMessage();
        } finally {
            if (sb != null) sb.append("!");
        }
    }

    public static String testMutf8AndLongDouble() {
        long big = 987654321012345L;
        double d = 3.141592653589793;
        String cyr = "Привет из HotSpot";
        String emoji = "🚀🔥";
        String nul = "A\u0000B";
        return cyr + " " + emoji + " len=" + nul.length() + " sum=" + (big + (long) d);
    }

    public static String getMarker() {
        return "ORIGINAL_MARKER";
    }

    public static int computeToRewrite(int n) {
        return -1;
    }

    public static void main(String[] args) throws Exception {
        Point p = new Point(7, 42L, "origin");
        Shape s1 = new Circle(2.0);
        Shape s2 = new Rect(3.0, 4.0);

        System.out.println("IDY: " + testInvokeDynamic("JVM21", 5));
        System.out.println("REC: " + p + " eq=" + p.equals(new Point(7, 42L, "origin")));
        System.out.println("SEAL: " + (long) (s1.area() + s2.area()));
        System.out.println("SW: " + testSwitches(1) + "/" + testSwitches(3));
        System.out.println("TRY: " + testTryCatchAndWide(10) + " / " + testTryCatchAndWide(-900));
        System.out.println("MUTF8: " + testMutf8AndLongDouble());
        System.out.println("MARKER: " + getMarker());

        HellTag mTag = HellTest.class.getMethod("testInvokeDynamic", String.class, int.class).getAnnotation(HellTag.class);
        HellTag cTag = HellTest.class.getAnnotation(HellTag.class);
        System.out.println("ANNO_METHOD: " + (mTag != null ? mTag.value() : "none"));
        System.out.println("ANNO_CLASS: " + (cTag != null ? cTag.value() : "none"));
        System.out.println("REWRITTEN: " + computeToRewrite(10));
    }
}
