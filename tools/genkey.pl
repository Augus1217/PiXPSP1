#!/usr/bin/perl
# keygen.pl: generate Windows XP SP1 product keys (CD keys) for the PiXPSP1 builds.
#
# A product key is 25 characters of the alphabet BCDFGHJKMPQRTVWXY2346789, the base-24
# representation of a 114-bit integer: bits 0..30 are the data (serial << 1 | upgrade),
# bits 31..58 the 28-bit hash e, bits 59..113 the 55-bit signature s. The builds check it
# with pidgen.dll's short signature (ported/base/ntsetup/pidgen/lib/shortsig): an elliptic
# curve y^2 = x^3 + x over a 384-bit prime field, where (e, s) is good when
# e == SHA-1(data || sG + eK) truncated to 28 bits. The private key of the Professional
# retail key set (00044.pub, the set the builds take) is known, so keys can be made here.
#
# Usage:  tools/keygen.pl [-n COUNT] [-c CHANNEL] [-s SEQUENCE] [-u UPGRADE] [-k SET] [-v]
#         tools/keygen.pl -V KEY [-k SET]          verify a key
#
#   -n COUNT     number of keys (default 1)
#   -c CHANNEL   channel ID, 0..999 (default 640, retail)
#   -s SEQUENCE  sequence, 0..999999 (default random)
#   -u UPGRADE   upgrade flag, 0 or 1 (default 0)
#   -k SET       key set: 00044 (Professional retail, default), 00045 (Professional OEM),
#                00046/00047 (XP VLK), 00000/00001 (Windows 98), 00008/00009 (PLUS!),
#                00010/00019 (Windows 2000)
#   -v           verify each key with the same check before printing it
#   -V KEY       verify KEY and print its data and hash
use strict; use warnings;
use Math::BigInt;
use Digest::SHA qw(sha1);

my $ALPHABET = 'BCDFGHJKMPQRTVWXY2346789';

# The key sets: p, a, b, G, K, the order n of G, and the signing scalar (n - discrete log of K).
my %SETS = (
    '00044' => { name => 'Windows XP Professional (retail)', dd => 22,
        p   => '9e9c1b126af9f2f1d2e3db511a25d4b756b99c6658037b8072ee040631dc8d60211d6c5d36991ce68be8c3021d8c9b71',
        a   => '1', b => '0',
        gx  => '8cd08e611095470e5262bc6e8c736ce9a7288cfc58a05a0a370c16a9beed350e53fce1b0ff66f4067c8579100da43b7f',
        gy  => '21feff7a1842ca02dccea83ea51c51118565d3d3c696080f8afc3cc474838c219b565dac9b131e8d1236c0f410fda2b0',
        kx  => '8c063d018f0ecfb0575a221c94ccca60815d7a47c1954d9140ae3370d5fc95fe5a1b978ef34b7335988028349a591b31',
        ky  => '577a2b671c6fb6ca56a684e02ebddfea530bd8ade435a8e6768b53aaafeade7d388957d76f0b95e7616c2bc7c394f43a',
        n   => 'c5d216793fc0d9',
        priv => '57db8dd332e91c' },
    '00045' => { name => 'Windows XP Professional (OEM)', dd => 22,
        p   => 'dfb971f2b49b5e229c29a6f3b07b882646fe0bbdcf830a142744b04d7a4808e051ea8e87852dd8a5b531bae7300de481',
        a   => '1', b => '0',
        gx  => 'b480b2dd636eead3a1cf69ef2ed9c34c3a9b0d8ebbae5e113cc5801a8776df2a862ec56c225bb8a77905b73b3f08f695',
        gy  => 'b1cb220c355923ccb337c42f150ceb04aa6cd6bf38094f6f8636b12938614f99c8effe17ab0079ac1a53176a4a38b2eb',
        kx  => '1f2e50ffb161460bec5f757c0e2d3ae9e97cb8d02caaa551bb5aac93bd6e2a246b7e4d8d56745cb1bbf0210186b15803',
        ky  => '609ec879ff0ef10b617afaf5f4c9208dac4c2f743adc165dc236a70eb817f52669a2e1e8a034ca714dce26639094761b',
        n   => 'a586499ba34631',
        priv => '7e6627ffebeb87' },
    '00046' => { name => 'Windows XP Professional (VLK)', dd => 23,
        p   => '92ddcf14cb9e71f4489a2e9ba350ae29454d98cb93bdbcc07d62b502ea12238ee904a8b20d017197aae0c103b32713a9',
        a   => '1', b => '0',
        gx  => '46e3775ece21b0898d39bea57050d422a0af989e497962baee2cb17e0a28d5360d5476b8dc966443e37a14f1aef37742',
        gy  => '7c8e741d2c34f4478e325469cd491603d807222c9c4ac09ddb2b31b3ce3f7cc191b3580079932bc6bef70be27604f65e',
        kx  => '5d8dbe75198015ec41c45aab6143542eb098f6a5cc9ce4178a1b8a1e7abbb5bc64df64faf6177dc1b0988ab00ba94bf8',
        ky  => '23a2909a0b4803c89f910c7191758b48746cea4d5ff07667444acdb9512080dbca55e6ebf30433672b894f44ace92bfa',
        n   => 'db6b4c58efbafd',
        priv => '565b0dff8496c8' },
    '00000' => { name => 'Windows 98 (retail)', dd => 22,
        p   => '93f34fd7bdc8df5f787860191295d56f1ef319a4755b838304ad872ed9bdb0a2e33576e1ed486d883da6a790ecc27919',
        a   => '1', b => '0',
        gx  => 'f260835cbc337e7acb63e6603215aff4d68e8abaf0ddaadfe0a1f987e5920cdfbcd078b093f8f5a106b1823948061a9',
        gy  => '19b095291fa449d6504e66d594b32ae6bd5641597fdd93dca3acd3afbb25acc882e15463b772c663135f401d7ebf8a7c',
        kx  => '7b751c442e66791e735c4d78de2b4d24f4fc507ea9f5438616d059a101a5bf647108e4f5b428f3c34509482bcb449ce6',
        ky  => '20f7671751e957b6a1e081d0ac040a64e6a7e96e27731b47b28dc7a94b3e99ef415a1658ed113c5231678907a8b02692',
        n   => '96dcd7d1233f55',
        priv => 'd8f52a43a615f' },
    '00001' => { name => 'Windows 98 (OEM)', dd => 22,
        p   => '8ced085eb6834e74c54d9b34f6ab0e81443a0eb6ef9983163bbee4a724f19a2bfc649acf3a7c2a0e61c28e4f209158d9',
        a   => '1', b => '0',
        gx  => '4558ca3fc5b23cbd183f0d3783721b92e82cc4c478d30053a2e17b2c8e844c89c7fc88230c23a53ade1b427c393dd4d7',
        gy  => '4fb2869bd3e22ba8653985b5569ef76b04275039fad2012f171f68a81df7c962748d4daa0f9e1aebb550a16a5e968b7b',
        kx  => '177b34ecbabfbe27b2c8def4ceb865eca76e466b4cb72825f5f3b946efd1c4f27c13f8144f0511b8ac8bbfac9c5287b9',
        ky  => '59aa0de6efe143ce5b074a237e750343e336bf09bbfb33acd6ef2d271f49332d16cd4a3c56948a809c9c8e5003ee9000',
        n   => 'a179d3bab9e035',
        priv => '63a5ac3d09c01c' },
    '00008' => { name => 'PLUS! for Windows XP', dd => 22,
        p   => 'f2513a9a5d9f691276a85d656728604faa691f5b7d7e57e7469d6059bd1f2a508d619e4136ca1c54d322c72208c80221',
        a   => '1', b => '0',
        gx  => '857e51e80a3f69686d64e799eff38ea86c8165114b9dadbf286ec45044970f9d3573df91189b8dd84c41cb199d67342b',
        gy  => '3ef5bf5af0f6fd395cbdd3e2a220e55bd72f66afbe011a82b8cfa81f1bb81e2ee605cefc32a419981ab88beeb727c05f',
        kx  => '9e197211eac2803ed16204062e95113ad71834a81da256049f97b01bcd8ba64e7dad57d9a6be41f59cfbb8dba3f6c88e',
        ky  => '5b1734dfbedde4302d664f963a6edf9964857dc7b1b79e844ed18f2ae14441e1a2804ae950e193bfd6d7c5fbafd4ea21',
        n   => 'cd383f03ddff1d',
        priv => '34aa22e7ef1938' },
    '00009' => { name => 'PLUS! for Windows XP (OEM)', dd => 22,
        p   => 'ca371c0bdfb7f6eb4f6d0986e3cce355781c1545a9200e7c6bed07ac08e7d820e1438d7e73200097e8736898b4e0e231',
        a   => '1', b => '0',
        gx  => '7038cf78eb88d2ff9041171f1f01aaaccec1df0d3d77001caaaa49fd51946bce960c0e00e012e2c7d5588cc6e35af6a2',
        gy  => '46cdbe51b28001773d6dd72cbf7bdc6de46aae450f243874786966ebb56c334665ce3025a7d178f8ba04a7cf115ff4fd',
        kx  => '44c43403a1ec2a9fc98a1e39fff24651fb5528f83d49d2e386958341ecfc6923a07619b995966330826faa230b22e994',
        ky  => '80103b1b32f21846f5fa4d372d7e3c7251477b44550e4d0526d136d42eba89d1829cec1d27cc8d8019ba38cdcc2df772',
        n   => '9ebeb27290c229',
        priv => '33887173cbbc23' },
    '00010' => { name => 'Windows 2000 Server', dd => 22,
        p   => 'f197163d2f8c82db51a96f70fb47db45f69007c0affde466992131f91cb2f6b1590b3facb11d4b00cb8f5281582ba181',
        a   => '1', b => '0',
        gx  => '9b98288cf83554d86394c7a47e99126e63a288299bdd2183d694a503daea929242a904ed31e5ad897091cee62d0d8edf',
        gy  => 'be1eaef17b541646a3fa15ad0d2cdf37187001594d1f54b3d3b2af936a984726471cf4ab49fd82599e7569bb7e09a837',
        kx  => '68eb763e974b7a5bb353f1f296103b37b0a6a6c706dcfac64941a7dec4fbd2df32dbff8ba299954b2623a7f39b65b4de',
        ky  => '4bad089ca1efc5d6c0c9d523ddba63635919025ac3ca7334bd4675aec6c4d7ff4c0156b755441e776eff89eabb710054',
        n   => 'ad3f5c12d3a761',
        priv => '90e24922a88832' },
    '00019' => { name => 'Office for Mac 2004 / 2008', dd => 22,
        p   => 'd33d46bcf4b09c2de54b02f46cb1d1c5aad04918c3eab7e4c5a7d0f74973d1104600d3df0b0347179f19a1f08676dd89',
        a   => '1', b => '0',
        gx  => 'b260c5260b78ee306e3666b8d4dd47dcf74fe783be8f914708a4095782cf6d3e7fbf38cfe94d49f50036ad0f540e56ef',
        gy  => 'a732a51b65fa59bff82bbf6e60cdbbfca18d5d87c9974a2212275c4d237cf0785f87b07b1ac458925329122571306c4a',
        kx  => '17fc4907bd9156742da6747fc28db616108d63909390db2f2484528b3d8981d366c93528f3e964da37aa2d98f158b700',
        ky  => 'ac11ee4e1cea69f1ea1325be9e6cf25102c2daa4d04d01f6ea6a4c6d73105c7cac99c54a11ef1340a279899339ffacd7',
        n   => '89beec06cfc275',
        priv => '50fc2c1527833c' },
    '00047' => { name => 'Windows XP Professional (VLK OEM)', dd => 23,
        p   => 'b211c74af6a89d9377e6c1a581cd0d9ea337c453f3687c4fc076ae180ed55c39516a09d84fb7874dbb20d4ed8b96b221',
        a   => '1', b => '0',
        gx  => 'a84d5117366275e78b19ab28c2b394e9b6e8adf9a928b8f0b5ffbd10715fc4904c481eee54f0d2d4840c3d3d4c1ed504',
        gy  => '70d8a1c43c4f27b230dca8975a72bf9d4808b2b42f16b0e3876eb763ab824cd1c8b7b9c2f42af9fcaf142731247f6a2b',
        kx  => '413d6f7a41c02a2a28d4d5d04fb627d6f5e77ab7b5245af73fae2b57e6321913e1a7d779213868bab97e4635a06617a8',
        ky  => '3c5fa9e81a05652cf7d4e6bed3a7979a70667d7f38103396bbd0f784879cbb9fbabedc860e5af123f263062669873918',
        n   => 'ddd873abc9bed9',
        priv => '74764e97bf0c4e' },
);

sub bi { Math::BigInt->new($_[0]) }
sub hx { Math::BigInt->from_hex($_[0]) }

sub mod {
    my ($x, $m) = @_;
    my $r = $x->copy->bmod($m);
    $r->badd($m) if $r->is_neg;
    return $r;
}

sub le_bytes {
    my ($n, $len) = @_;
    my $hex = $n->as_hex;
    $hex =~ s/^0x//;
    $hex = '0' . $hex if length($hex) % 2;
    my $b = reverse pack('H*', $hex);
    $b .= "\0" x ($len - length($b)) if length($b) < $len;
    return substr($b, 0, $len);
}

sub pt_add {
    my ($P, $Q, $p, $a) = @_;
    return $Q unless defined $P;
    return $P unless defined $Q;
    my ($x1, $y1) = @$P;
    my ($x2, $y2) = @$Q;
    my $lam;
    if ($x1->copy->bcmp($x2) == 0) {
        return undef if mod($y1->copy->badd($y2), $p)->is_zero;
        my $num = mod($x1->copy->bmul($x1)->bmul(3)->badd($a), $p);
        my $den = mod($y1->copy->bmul(2), $p);
        $lam = mod($num->bmul($den->bmodinv($p)), $p);
    } else {
        my $num = mod($y2->copy->bsub($y1), $p);
        my $den = mod($x2->copy->bsub($x1), $p);
        $lam = mod($num->bmul($den->bmodinv($p)), $p);
    }
    my $x3 = mod($lam->copy->bmul($lam)->bsub($x1)->bsub($x2), $p);
    my $y3 = mod($lam->copy()->bmul($x1->copy->bsub($x3))->bsub($y1), $p);
    return [$x3, $y3];
}

sub pt_mul {
    my ($k, $P, $p, $a) = @_;
    my $R;
    my $Q = $P;
    $k = $k->copy;
    while ($k->is_pos) {
        $R = pt_add($R, $Q, $p, $a) if $k->is_odd;
        $Q = pt_add($Q, $Q, $p, $a);
        $k->brsft(1);
    }
    return $R;
}

sub hash_msg {
    my ($pData, $P, $p) = @_;
    my ($x, $y) = @$P;
    my $msg = pack('V', $pData) . le_bytes($x, 48) . le_bytes($y, 48);
    my $d = sha1($msg);
    return unpack('V', substr($d, 0, 4)) >> 4 & 0xFFFFFFF;
}

sub base24 {
    my ($n) = @_;
    $n = $n->copy;
    my $s = '';
    for (my $i = 0; $i < 25; $i++) {
        my $r = $n->copy->bmod(24)->numify;
        $s = substr($ALPHABET, $r, 1) . $s;
        $n->bdiv(24);
    }
    return $n->is_zero ? $s : undef;
}

sub unbase24 {
    my ($s) = @_;
    $s =~ s/-//g;
    return undef unless length($s) == 25;
    my $n = bi(0);
    for my $c (split //, $s) {
        my $i = index($ALPHABET, $c);
        return undef if $i < 0;
        $n->bmul(24)->badd($i);
    }
    return $n;
}

sub format_key {
    my ($s) = @_;
    return join('-', $s =~ /(.{5})/g);
}

sub random_below {
    my ($n) = @_;
    my $r;
    do {
        $r = bi(int(rand(2147483648)))->blsft(32)->badd(int(rand(4294967296)));
        $r = mod($r, $n);
    } while ($r->is_zero);
    return $r;
}

sub generate_key {
    my ($set, $channel, $sequence, $upgrade) = @_;
    my $p = hx($set->{p});
    my $a = hx($set->{a});
    my $G = [hx($set->{gx}), hx($set->{gy})];
    my $n = hx($set->{n});
    my $priv = hx($set->{priv});
    my $pData = ($channel * 1000000 + $sequence) << 1 | $upgrade;
    my $limit = bi(1)->blsft(55);
    while (1) {
        my $c = random_below($n);
        my $R = pt_mul($c, $G, $p, $a);
        my $h = hash_msg($pData, $R, $p);
        my $s = mod($priv->copy->bmul($h)->badd($c), $n);
        next if $s->copy->bcmp($limit) >= 0;
        my $key = $s->copy->blsft(59)->badd(bi($h)->blsft(31))->badd($pData);
        return ($key, $pData, $h, $s);
    }
}

sub verify_key {
    my ($set, $key_str) = @_;
    my $n = unbase24($key_str);
    return 0 unless defined $n;
    my $p = hx($set->{p});
    my $a = hx($set->{a});
    my $G = [hx($set->{gx}), hx($set->{gy})];
    my $K = [hx($set->{kx}), hx($set->{ky})];
    my $pData = $n->copy->band(0x7FFFFFFF)->numify;
    my $h = $n->copy->brsft(31)->band(0xFFFFFFF)->numify;
    my $s = $n->copy->brsft(59);
    return 0 if $s->copy->bcmp(bi(1)->blsft(55)) >= 0;
    my $P = pt_add(pt_mul($s, $G, $p, $a), pt_mul(bi($h), $K, $p, $a), $p, $a);
    return 0 unless defined $P;
    return hash_msg($pData, $P, $p) == $h;
}

sub product_id {
    my ($set, $pData) = @_;
    my $serial = $pData >> 1;
    my $channel = int($serial / 1000000);
    my $sequence = $serial % 1000000;
    my $sum = 0;
    $sum += $_ for split //, sprintf('%06d', $sequence);
    my $check = (7 - ($sum % 7)) % 7;
    return sprintf('55274-%03d-%06d%d-%02d%03d', $channel, $sequence, $check, $set->{dd}, int(rand(1000)));
}

my ($count, $channel, $sequence, $upgrade, $set_id, $verify, $verify_key) = (1, 640, undef, 0, '00044', 0, undef);
while (@ARGV) {
    my $o = shift;
    if ($o eq '-n') { $count = shift }
    elsif ($o eq '-c') { $channel = shift }
    elsif ($o eq '-s') { $sequence = shift }
    elsif ($o eq '-u') { $upgrade = shift }
    elsif ($o eq '-k') { $set_id = shift }
    elsif ($o eq '-v') { $verify = 1 }
    elsif ($o eq '-V') { $verify_key = shift }
    elsif ($o eq '-h' || $o eq '--help') {
        print "Usage: $0 [-n COUNT] [-c CHANNEL] [-s SEQUENCE] [-u UPGRADE] [-k SET] [-v]\n";
        print "       $0 -V KEY [-k SET]\n";
        exit 0;
    } else { die "$0: unknown option $o\n" }
}
$set_id = sprintf('%05d', $set_id) if $set_id =~ /^\d+$/;
my $set = $SETS{$set_id} or die "$0: no key set $set_id\n";
die "$0: key set $set_id has no curve data\n" if $set->{p} eq '0';
die "$0: channel must be 0..999\n" unless $channel >= 0 && $channel <= 999;
die "$0: upgrade must be 0 or 1\n" unless $upgrade == 0 || $upgrade == 1;

if (defined $verify_key) {
    my $ok = verify_key($set, $verify_key);
    if ($ok) {
        my $n = unbase24($verify_key);
        my $pData = $n->copy->band(0x7FFFFFFF)->numify;
        my $h = $n->copy->brsft(31)->band(0xFFFFFFF)->numify;
        printf "valid: data 0x%08x, hash 0x%07x\n", $pData, $h;
    } else {
        print "invalid\n";
    }
    exit($ok ? 0 : 1);
}

for (my $i = 0; $i < $count; $i++) {
    my $seq = defined $sequence ? $sequence : int(rand(1000000));
    die "$0: sequence must be 0..999999\n" unless $seq >= 0 && $seq <= 999999;
    my ($key, $pData, $h, $s) = generate_key($set, $channel, $seq, $upgrade);
    my $str = base24($key);
    die "$0: key too long\n" unless defined $str;
    my $ok = verify_key($set, $str);
    die "$0: generated key does not verify\n" unless $ok;
    print format_key($str), "\n";
    if ($verify) {
        printf "  %s: data 0x%08x, hash 0x%07x, signature %s, product ID %s\n",
            $set->{name}, $pData, $h, $s->as_hex, product_id($set, $pData);
    }
}
