// String.valueOf(x) becomes t = "" + x; Integer.toString(c) on a char takes its code first.
public class Main {
    public static void main(String[] args) {
        int n = 7;
        char c = 'A';
        String a = String.valueOf(n);
        String b = Integer.toString(c);
        System.out.println(a + b);
    }
}
