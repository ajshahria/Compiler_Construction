// flags: --run
// input: Ada 7
import java.util.Scanner;

public class Main {
    public static void main(String[] args) {
        Scanner scanner = new Scanner(System.in);
        System.out.print("Enter your first name: ");
        String name = scanner.next();
        int n = scanner.nextInt();
        char c = 'x';
        boolean ok = n > 5;
        float f = 2.5;
        System.out.print(name);
        System.out.print(' ');
        System.out.print(n + 1);
        System.out.print(c);
        System.out.print(ok);
        System.out.print(f);
        System.out.println("");
        System.out.println("Hello, " + name + "!");
        scanner.close();
    }
}
