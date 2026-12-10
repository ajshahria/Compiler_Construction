public class Main {
    static void nothing() {
        return;
    }
    public static void main(String[] args) {
        float f = 2.5;
        boolean b = true;
        String s = "hi";
        String x = Integer.toString(f);
        String y = Integer.toString(b);
        String z = Integer.toString(s);
        String w = String.valueOf(nothing());
        int k = String.valueOf(5);
        String ok = String.valueOf(s);
    }
}
