// char and String (bonus): == on strings, a String[] array, a String in an
// int, an int variable in a char, the wrong read for the type, charAt other
// than 0, - on a String and an uninitialized String.
import java.util.Scanner;

class StringErrors {
    public static void main(String[] args) {
        Scanner sc = new Scanner(System.in);
        String a = "x";
        String b = "y";
        boolean same = a == b;
        String[] names = {"a", "b"};
        int n = "5";
        int k = 66;
        char c = k;
        char d = sc.next();
        String w = sc.next().charAt(0);
        char e = sc.next().charAt(1);
        String f = a - 1;
        String g;
        System.out.println(g);
    }
}
