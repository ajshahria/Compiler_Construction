// flags: --asm
// Enhanced for in x86: the hidden index x.i is a valid assembly symbol.
public class Main {
    public static void main(String[] args) {
        int[] arr = {10, 20, 30};
        int sum = 0;
        for (int x : arr) sum = sum + x;
        System.out.println(sum);
    }
}
