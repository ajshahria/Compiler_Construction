// flags: --run
// input: Ada 36 yes and more
// char and String (bonus): String and char variables, + joining text (with
// an int, a char and a float), sc.next(), sc.nextInt(), sc.next().charAt(0),
// sc.nextLine() (the rest of the line), char arithmetic and switch on a char.
import java.util.Scanner;

class Strings {
    static String greet(String name) {
        return "Hello, " + name + "!";
    }

    public static void main(String[] args) {
        Scanner sc = new Scanner(System.in);
        String name = sc.next();
        int age = sc.nextInt();
        char answer = sc.next().charAt(0);
        String rest = sc.nextLine();
        System.out.println(greet(name));
        System.out.println(name + " is " + age + ", next year " + (age + 1));
        System.out.println("answer: " + answer + ", rest: [" + rest + "]");
        char c = 'a';
        char d = 66;
        int code = c;
        System.out.println(c);
        System.out.println(d);
        System.out.println(code + 1);
        System.out.println("" + c + d + '\t' + 2.5);
        switch (answer) {
            case 'y':
                System.out.println("yes");
                break;
            default:
                System.out.println("no");
        }
        String s = "";
        for (int i = 0; i < 3; i++) {
            s = s + i;
        }
        System.out.println(s);
    }
}
