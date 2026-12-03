package argon2

import (
	"bytes"
	"fmt"
	"testing"

	ref "golang.org/x/crypto/argon2"
)

func TestMatchesXCrypto(t *testing.T) {
	t.Logf("accelerated (cgo+NEON) build: %v", Accelerated)
	pwds := [][]byte{nil, []byte("p"), []byte("password"), bytes.Repeat([]byte{0xA5}, 300)}
	salts := [][]byte{nil, []byte("s"), []byte("somesalt"), bytes.Repeat([]byte{0x5A}, 64)}
	type params struct {
		time, mem uint32
		threads   uint8
		keyLen    uint32
	}
	var ps []params
	for _, tm := range []uint32{1, 2, 3} {
		for _, th := range []uint8{1, 2, 4} {
			for _, mem := range []uint32{1, 8, 64, 100, 1024} { // 1,8 exercise the minimum-memory clamp; 100 the round-down
				for _, kl := range []uint32{1, 3, 32, 64, 65, 129} {
					ps = append(ps, params{tm, mem, th, kl})
				}
			}
		}
	}
	n := 0
	for _, p := range ps {
		pw, sa := pwds[n%len(pwds)], salts[(n/3)%len(salts)]
		n++
		name := fmt.Sprintf("t%d_m%d_p%d_k%d", p.time, p.mem, p.threads, p.keyLen)
		t.Run(name, func(t *testing.T) {
			if got, want := IDKey(pw, sa, p.time, p.mem, p.threads, p.keyLen), ref.IDKey(pw, sa, p.time, p.mem, p.threads, p.keyLen); !bytes.Equal(got, want) {
				t.Fatalf("IDKey mismatch\n got  %x\n want %x", got, want)
			}
			if got, want := Key(pw, sa, p.time, p.mem, p.threads, p.keyLen), ref.Key(pw, sa, p.time, p.mem, p.threads, p.keyLen); !bytes.Equal(got, want) {
				t.Fatalf("Key mismatch\n got  %x\n want %x", got, want)
			}
		})
	}
}

// Official RFC 9106 / x/crypto test vectors parameters (t=3, m=32 KiB, p=4).
func TestRFC9106Params(t *testing.T) {
	pw := bytes.Repeat([]byte{0x01}, 32)
	salt := bytes.Repeat([]byte{0x02}, 16)
	got := IDKey(pw, salt, 3, 32, 4, 32)
	want := ref.IDKey(pw, salt, 3, 32, 4, 32)
	if !bytes.Equal(got, want) {
		t.Fatalf("got %x want %x", got, want)
	}
}

func TestPanics(t *testing.T) {
	for name, f := range map[string]func(){
		"time":    func() { IDKey([]byte("p"), []byte("saltsalt"), 0, 64, 1, 32) },
		"threads": func() { IDKey([]byte("p"), []byte("saltsalt"), 1, 64, 0, 32) },
	} {
		func() {
			defer func() {
				if recover() == nil {
					t.Errorf("%s: expected panic", name)
				}
			}()
			f()
		}()
	}
}

func BenchmarkIDKey(b *testing.B) {
	pw, salt := []byte("password"), []byte("somesaltsomesalt")
	for _, c := range []struct {
		name    string
		t, m    uint32
		threads uint8
	}{
		{"t1_m64MiB_p1", 1, 64 * 1024, 1},
		{"t3_m64MiB_p4", 3, 64 * 1024, 4},
		{"t1_m19MiB_p1_OWASP", 2, 19 * 1024, 1},
	} {
		b.Run("cgo/"+c.name, func(b *testing.B) {
			for i := 0; i < b.N; i++ {
				IDKey(pw, salt, c.t, c.m, c.threads, 32)
			}
		})
		b.Run("xcrypto/"+c.name, func(b *testing.B) {
			for i := 0; i < b.N; i++ {
				ref.IDKey(pw, salt, c.t, c.m, c.threads, 32)
			}
		})
	}
}
