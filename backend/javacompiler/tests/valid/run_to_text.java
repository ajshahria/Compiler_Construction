// flags: --run
// String.valueOf(x) gives any value as text; Integer.toString(n) an int (a char gives its code).
public class Main {
    public static void main(String[] args) {
        String s = String.valueOf(5) + "3";
        System.out.println("Sum: " + s);
        int n = 42;
        float f = 2.5;
        char c = '3';
        boolean b = true;
        System.out.println(String.valueOf(n) + "|" + String.valueOf(f) + "|" + String.valueOf(c) + "|" + String.valueOf(b));
        System.out.println(Integer.toString(n) + "|" + Integer.toString(c) + "|" + Integer.toString(n * 2));
    }
}
