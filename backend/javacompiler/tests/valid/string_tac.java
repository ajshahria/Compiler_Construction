// flags: --tac
// TAC for char and String (bonus): constants keep their quotes, + with a
// String is an ordinary +, next() is read and nextLine() is readl.
import java.util.Scanner;

class StringTac {
    public static void main(String[] args) {
        Scanner sc = new Scanner(System.in);
        String name = sc.next();
        String line = sc.nextLine();
        char c = 'A';
        String text = "Hi, " + name + c;
        System.out.println(text + line);
    }
}
