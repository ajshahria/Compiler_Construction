// flags: --run
// input: hello 41
// Math.max/min/abs/sqrt/PI, Integer.parseInt, Double.parseDouble, s.length(),
// s.charAt(i), and a whole double printed as 5.0 (output identical to java).
import java.util.Scanner;

public class Builtins {
    public static void main(String[] args) {
        Scanner sc = new Scanner(System.in);
        String word = sc.next();
        String num = sc.next();
        int a = 7, b = -12;
        double d = 2.25;
        System.out.println(Math.max(a, b) + " " + Math.min(a, b) + " " + Math.abs(b));
        System.out.println(Math.max(a, d));
        System.out.println(Math.sqrt(d));
        System.out.println(Math.sqrt(16));
        System.out.println(Math.abs(-2.5));
        System.out.println(Math.PI * 2 > 6.28);
        int n = Integer.parseInt(num);
        System.out.println(n + 1);
        double half = Double.parseDouble("2.5") / 2;
        System.out.println(half);
        System.out.println(word.length());
        for (int i = word.length() - 1; i >= 0; i--) {
            System.out.print(word.charAt(i));
        }
        System.out.println();
        char first = word.charAt(0);
        System.out.println(first == 'h');
        double x = 5;
        System.out.println(x);
        System.out.println(x / 2);
        sc.close();
    }
}
