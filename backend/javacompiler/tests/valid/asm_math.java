// flags: --asm
// Assembly for Math.max/min/abs/sqrt on ints and floats.
public class M {
    public static void main(String[] args) {
        int a = 7, b = -12;
        float f = 2.25f, g = -3.5f;
        System.out.println(Math.max(a, b));
        System.out.println(Math.min(a, b));
        System.out.println(Math.abs(b));
        System.out.println(Math.max(f, g));
        System.out.println(Math.min(f, g));
        System.out.println(Math.abs(g));
        System.out.println(Math.sqrt(f));
        System.out.println(Math.sqrt(a + 9));
    }
}
