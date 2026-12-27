#!/usr/bin/perl
# genkey.pl: generate Windows XP SP1 product keys (CD keys) for the PiXPSP1 builds, or
# recommend one from an options file (tools/genkey.opt) for any OS/product.
#
# A product key is 25 characters of the alphabet BCDFGHJKMPQRTVWXY2346789, the base-24
# representation of a 114-bit integer: bits 0..30 are the data (serial << 1 | upgrade),
# bits 31..58 the 28-bit hash e, bits 59..113 the 55-bit signature s. The builds check it
# with pidgen.dll's short signature (ported/base/ntsetup/pidgen/lib/shortsig): an elliptic
# curve y^2 = x^3 + x over a 384-bit prime field, where (e, s) is good when
# e == SHA-1(data || sG + eK) truncated to 28 bits. The private key of the Professional
# retail key set (00044.pub, the set the builds take) is known, so keys can be made here.
#
# Usage:  tools/genkey.pl [-n COUNT] [-c CHANNEL] [-s SEQUENCE] [-u UPGRADE] [-k SET] [-v]
#         tools/genkey.pl -V KEY [-k SET]          verify a key
#         tools/genkey.pl -d KEY [-k SET]          decode a key (channel, sequence, upgrade, hash, signature)
#         tools/genkey.pl -f FILE [-p PRODUCT]     recommend a key from an options file
#         tools/genkey.pl -f FILE -l               list the products of an options file
#
#   -n COUNT     number of keys (default 1)
#   -c CHANNEL   channel ID, 0..999 (default 339, the channel of this distribution)
#   -s SEQUENCE  sequence, 0..999999 (default random)
#   -u UPGRADE   upgrade flag, 0 or 1 (default 0)
#   -k SET       key set: 00044 (Professional retail, default), 00045 (Professional OEM),
#                00046/00047 (XP VLK), 00002/00003 (Windows 98), 00000/00001 (Windows CE),
#                00008/00009 (PLUS!), 00010 (Windows 2000 Server), 00012 (Office Communicator
#                2007), 00018 (Windows 2000 Professional), 00019 (Windows 2000 Server /
#                Professional), 00040/00041 (XP Evaluation), 00042/00043 (XP Home),
#                00024/00025 (Office for Mac 2004 / 2008)
#   -v           verify each key with the same check before printing it
#   -V KEY       verify KEY and print its data and hash
#   -d KEY       decode KEY and print its channel, sequence, upgrade, hash and signature
#   -f FILE      options file (see tools/genkey.opt): one [product] section per OS, naming
#                the files to read (pub= the .pub public key of the set, setupp= the media's
#                setupt.ini) and the key set and channel to recommend
#   -p PRODUCT   the [product] section of the options file to recommend a key for
#   -l           list the products of the options file and exit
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
    '00000' => { name => 'Windows CE Platform Builder 3', dd => 22,
        p   => '93f34fd7bdc8df5f787860191295d56f1ef319a4755b838304ad872ed9bdb0a2e33576e1ed486d883da6a790ecc27919',
        a   => '1', b => '0',
        gx  => 'f260835cbc337e7acb63e6603215aff4d68e8abaf0ddaadfe0a1f987e5920cdfbcd078b093f8f5a106b1823948061a9',
        gy  => '19b095291fa449d6504e66d594b32ae6bd5641597fdd93dca3acd3afbb25acc882e15463b772c663135f401d7ebf8a7c',
        kx  => '7b751c442e66791e735c4d78de2b4d24f4fc507ea9f5438616d059a101a5bf647108e4f5b428f3c34509482bcb449ce6',
        ky  => '20f7671751e957b6a1e081d0ac040a64e6a7e96e27731b47b28dc7a94b3e99ef415a1658ed113c5231678907a8b02692',
        n   => '96dcd7d1233f55',
        priv => 'd8f52a43a615f' },
    '00001' => { name => 'Windows CE .Net Platform Builder 4', dd => 22,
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
    '00019' => { name => 'Windows 2000 Server / Professional', dd => 22,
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
    '00002' => { name => 'Windows 98 (retail)', dd => 22,
        p   => 'f2f1c54eb7f01ded40c52af55d4994d53d78c425292a91344d6a1d20be292045776ac9ca3d4d2337348e2177304cc3c1',
        a   => '1', b => '0',
        gx  => '541bd6f01e811d44308971a014a08dda42f97d1f2fe0d104946d4c7e3b02583d30f6a2816bd9af6120cc74df0d327b51',
        gy  => 'bb6eb8c546c6f1fdc55bef78a28c6b238225f9a79c85dadf5679e251b16775ee1a44fa0fb6f7157e49dfc511b014b208',
        kx  => 'd13b9794f20dfe26b8f1029330695244c3762c5f7ca58cc3de6015967384d7c9f6618c27c34ac6def764ae8ee3ec25b9',
        ky  => 'c055572b8b15fd56658c0bf146cba480d8e685bcc27a8ac6269fe3b399673682046580c3c4e5e45229262ce86e792574',
        n   => 'fd5bf182b5e5e9',
        priv => '95e1a9256a0149' },
    '00003' => { name => 'Windows 98 (OEM)', dd => 22,
        p   => 'ec224ff2613a9fe1411b51e89634643f79a272402ee146b012a3f71098c7e75df4bf8b3713c4f0ce56691ce56b9b5029',
        a   => '1', b => '0',
        gx  => 'b5e1957b19951b5523204a62fd83ab22056f59a13bf8aaaf16ac10b7540f8ea92ba28dbfa68996fa12510c024f912340',
        gy  => 'a84fbc02f311b1fd4521773e01821bd047f067c496ad54ce1504315cb88667d69130caa25efb2cb1e479ed50efb40d6b',
        kx  => '26ea9efe57ab6da485225a13ed66533c143f81b7b9528e38c8568bb726a8f0f5607da0e8d85aebf2e1425758b409e811',
        ky  => '1a7c4cebe5f3919e96876a447a813efcd920979e9610d2b2146a04fab1041b31ae65e24efa3e0b0d61622483655716c2',
        n   => 'e778e33aee6b3d',
        priv => 'b9e99b9bb9812e' },
    '00012' => { name => 'Office Communicator 2007', dd => 22,
        p   => '85fc84b75acf83ba5966db1a9702503e6b69c8f8015efb5ca4bc3208352767ddb4717c56c0ad6ef95841afc16d254f51',
        a   => '1', b => '0',
        gx  => '483ea70f3796523e4d92d071cb1505e5107941a4dd7319af2612522777a932132363c2407a1cf21219dbc464418dcb89',
        gy  => '2283eb554c5b7f098b92aa3df3a1035476d0ab6c631ef869f9d472b2450a449873e9bd6195560841fa739d4ca3c8c420',
        kx  => '35f112af7673c9773aee5aec6216443dbcd79d031664539818abab1c625015eab6807ee353495787cabeca40d3dfe55f',
        ky  => '56d34c40900e8623dee9bb36954a6159fc72b0258a219ce8e52a909fea789c6a4e6f348664000b907a039088d746d2b5',
        n   => 'da613e54652e99',
        priv => '291e7ac2fc42c' },
    '00018' => { name => 'Windows 2000 Professional', dd => 22,
        p   => '846d3f4ab6c214c5d7bff21a3e85c5b8df83cad6f2dfe8c5bd40fd4370a5f4fae970eb38a5a7924757e32d0d4a277e59',
        a   => '1', b => '0',
        gx  => '28ffff424ef8922bdcfae5b0d5f09786934d44389e6849ee3018e19f1608308e7b7069f9937b4a5a910cf0199f67e4ff',
        gy  => '614ca23583f6cc6a7f4f2d84cdb3b3b0835f17be5f9e15e60abecd9482b0d674772f0ce6b0b544022c246b5d6d593dcd',
        kx  => '389109ad9727224adabc55e11638b99f1ad851dd0a9688e792801dd80360cecee1baaf3a810b47d1c57bbb98575c873f',
        ky  => '1cdee3d5c14dc3b221a222ecdd923ce1b871f0b4a141e7a764076caf1b8d0270b4ef51ba2292941f3a943e5dea2d51bf',
        n   => 'c251b5ec78dc55',
        priv => '46006203fbe546' },
    '00040' => { name => 'Windows XP Professional Evaluation', dd => 22,
        p   => 'a412255832257452fee28a56888bd2061236d353455a3df7d8d95547ff4bd1a9ce36477a6915e039e74e994d6ce403ca769465020cc48d35da0acd3c7f3a3061',
        a   => '1', b => '0',
        gx  => '4d849e3884bef4acb1dd13e47d1a3a5c12230b3de91a819f4e71d10ffe12669400c9c4624a004df14df67e213fb8f6393393d6f7f072423c07c2c67bfe5800af',
        gy  => '32e7ffac5f47e4795876f958fed1a5711c9762672547b33bc2ffd6ca5e6adfe362c0e85021e4916c1d74420822f6eaafd2957a193c6d790e97ba1e252c80bcaa',
        kx  => '9056a1c7675ae4931cced536e3f966ca9f90375ebb44ba295e8c70c1bbc92a8a78ad6a95aa7b300f0e54951b8eddcb9d5e1b1d3618c047a6e3813b397e4b44f2',
        ky  => '872ead857b53f9c31e6b453407e2d2f21adf69a7f0b1777145464f4927b2140369a9f2c8dfb09d9e9ebe4d83f408bba5290cbebc3fbdabc9bccf61303b1b40c6',
        n   => '4b696292ff51bac9',
        priv => '452d3a3910138ab4' },
    '00041' => { name => 'Windows XP Professional Evaluation (OEM)', dd => 22,
        p   => 'c2192c33cb0a6a30cad395a610af1dd6fcf8b738ca14ba2620184911166be7d7e5ed1073b85e5c56beede484e4376625870e428678150dd60ba77ac7517fbf11',
        a   => '1', b => '0',
        gx  => 'baf3a790037644bea7ef693da0002d412f4bfb58b3e8c8fc4defce1461f08a04f1915792cf3038f1bb21f3efe01bae5d15a7ef7652be403efe35072bc781b578',
        gy  => 'bda4ba762db7582b61bb4aeaf50b2bfa18859eba407a0e0496d1e3f2bd1060fcf5d6acc71704cb585f519fa1c18cb6885bfa6f1857a7d3c097f4166b32dddd6e',
        kx  => '55364f4e34bbd22282355e6e0f18fd4406718497f34f8c67d5a5ce0a1946ffe74acd3a36e6277f346837e284ae831c82a0c64f4e357bc24ae5840a180d21c8dc',
        ky  => '4f8c9a7df4155180246f2cd856135c34af1e27be1262a736d5b68c7769f5b1fc77597fed52428bbf651d76fc74f9224a65efee5003eb45e19854f9df705cbf95',
        n   => '44627ca9827d4e3d',
        priv => '14241873c287c9f3' },
    '00042' => { name => 'Windows XP Home (retail)', dd => 22,
        p   => 'f71ff57dfca94058e0721b08a53e6a7ca5a7fcef42b27a8b92be1b7fcd82b2f3935ff6b9b584a3bb7b11be36a2e188a58438dc6584327906e910a9d063c23b59',
        a   => '1', b => '0',
        gx  => 'de3f7beb1deded6d07c56a7095933ab45b656f2107ea10d671154e7ce7639b83bc29fa4579253fbeaa608b36940cb6de7fa0c40cc9a4728bfa48e18cafa49e2d',
        gy  => '1554daa13526ea715e9c69c3dc44f3b835a2f38ff6d3343d25f98e973c3f5cea0e126eda4643bd5dabdf580aff70531b553dc2d5bd27e29c19c12b65d8392d8d',
        kx  => 'b28bc07d60aa0f393185917a9499e1b8ac90d36b3d8c7c783183a9c98bad2122f121fdc9b2aa1ca181c6fc4e68498fc5fd6793b2411dfd53df2115616c4c7d25',
        ky  => 'b80b4be1a48e95d01a87009eaa61fb24da6992be8b63ff8b27f445c1d5d08796edf460520bcacf403b78c1259f0a52d3c6b9de73bb92839bfe8c294626d4fcea',
        n   => '4947841b7fab500d',
        priv => '34f1b087e30cf22e' },
    '00043' => { name => 'Windows XP Home (OEM)', dd => 22,
        p   => '843e857234c649ee753a84dfca69ac65cecdb031f666275b6a048dae9dd17cdc232fba8f365e7fe31cc766b8ff8e39ff6cec313a8911c413935c508f49200351',
        a   => '1', b => '0',
        gx  => '361eae49439e0ed75965d5483974a36907986aa68f6947f35f43f145c53cf0f93e9b3650a6cc2da2c1366d6e58ec591a7b44e8fc901c9dd0cd0b73cb7115094a',
        gy  => '5b9aac3d496d84d8c71a729cb964f7d1e4013c414aad0d764650afc1560a100ad081c291d2c4418c6f4a8eeea6bc4c6b1f487e1a54ff352086c33d9447475ff6',
        kx  => '6ec320968d4dd636b2a9f07a057dda20b5079b63a98a5c4d3c37de87cbeb74672cceac59e21acac6967ddb6c7ba8d77df0486e4261bdf0ac681799b095845873',
        ky  => '24a6d776ebfea70c3e30d6a142ddc112232d73c45fd71854492bfda586b9d5c08cfb96d26619acd416b58ac4c5da4c2b15acaffa2cffde35d380f0d6bd446421',
        n   => '4ca80d007f53c101',
        priv => '25aa518df477b2f7' },
    '00024' => { name => 'Office for Mac 2004 / 2008', dd => 22,
        p   => '846d3f4ab6c214c5d7bff21a3e85c5b8df83cad6f2dfe8c5bd40fd4370a5f4fae970eb38a5a7924757e32d0d4a277e59',
        a   => '1', b => '0',
        gx  => '28ffff424ef8922bdcfae5b0d5f09786934d44389e6849ee3018e19f1608308e7b7069f9937b4a5a910cf0199f67e4ff',
        gy  => '614ca23583f6cc6a7f4f2d84cdb3b3b0835f17be5f9e15e60abecd9482b0d674772f0ce6b0b544022c246b5d6d593dcd',
        kx  => '389109ad9727224adabc55e11638b99f1ad851dd0a9688e792801dd80360cecee1baaf3a810b47d1c57bbb98575c873f',
        ky  => '1cdee3d5c14dc3b221a222ecdd923ce1b871f0b4a141e7a764076caf1b8d0270b4ef51ba2292941f3a943e5dea2d51bf',
        n   => 'c251b5ec78dc55',
        priv => '46006203fbe546' },
    '00025' => { name => 'Office for Mac 2004 / 2008 (OEM)', dd => 22,
        p   => 'c24b0e2e1434073303093ac1937e0ff6825f5865c73bd9459b624c2d6b8b21a9152bff7592a27993d82370e6cbb8e3e9',
        a   => '1', b => '0',
        gx  => '31470faa00f8182d27dd5273d65518e6dc77eaa1df896bef7f27bc4de617f48e518e63d01b13356d249cde7c2c311808',
        gy  => '257388d6e78e5ee760124650ee09b553a5303ac89c2c55ea29983f7f0556a3d6b4f04c72edb7eaa8db4ced787bab9cdf',
        kx  => '7231d554bfa7c11e95fd18db21b03419a63af9d0d672252fe376921172ef8743129667accaab527e1e482356b5e7d03c',
        ky  => '74fd9ce03124ccd5acbd297d0569ad3dc5356188455a8fb7dcda5a804c96bdab67d64a2b7cc120d4c459afd37200a0a',
        n   => 'a0c0644dabd0e9',
        priv => '37635e5174a42a' },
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
    my ($set, $pData, $rpc) = @_;
    $rpc = '55274' unless defined $rpc && $rpc ne '';
    my $serial = $pData >> 1;
    my $channel = int($serial / 1000000);
    my $sequence = $serial % 1000000;
    my $sum = 0;
    $sum += $_ for split //, sprintf('%06d', $sequence);
    my $check = (7 - ($sum % 7)) % 7;
    return sprintf('%s-%03d-%06d%d-%02d%03d', $rpc, $channel, $sequence, $check, $set->{dd}, int(rand(1000)));
}

# Read an options file: INI-like sections, one per OS/product. Returns
# (\@order, \%sections); each section is a hash of key=value fields.
sub read_options {
    my ($file) = @_;
    open my $fh, '<', $file or die "$0: cannot read $file: $!\n";
    my (@order, %sec);
    my $cur;
    while (my $line = <$fh>) {
        $line =~ s/\r?\n$//;
        $line =~ s/^\s+|\s+$//g;
        next if $line eq '' || $line =~ /^[#;]/;
        if ($line =~ /^\[(.*)\]$/) {
            $cur = $1;
            push @order, $cur unless exists $sec{$cur};
            $sec{$cur} ||= {};
        } elsif ($line =~ /^([A-Za-z0-9_.-]+)\s*=\s*(.*)$/) {
            die "$0: $file: '$1' outside a section\n" unless defined $cur;
            $sec{$cur}{lc $1} = $2;
        } else {
            die "$0: $file: cannot parse line $.: $line\n";
        }
    }
    close $fh;
    return (\@order, \%sec);
}

# Read a .pub public key file (the BINK resource of pidgen.dll): DWORD dwKeyIdx,
# then the SHORTSIGPUBKEY blob: cbKey, cdwHeader (7), unused, dwMagic, cdwModulus,
# cbitHash, cbitExp, then p, a, b, G.x, G.y, K.x, K.y as little-endian DWORD arrays.
sub read_pub {
    my ($path) = @_;
    open my $fh, '<:raw', $path or return undef;
    local $/; my $d = <$fh>; close $fh;
    return undef if length($d) < 4 + 7 * 4;
    my $idx = unpack('V', substr($d, 0, 4));
    my ($cbKey, $cdwHeader, $unused, $magic, $cdwModulus, $cbitHash, $cbitExp) =
        unpack('V7', substr($d, 4, 28));
    return undef if $cdwHeader != 7 || $cdwModulus < 1 || $cdwModulus > 32;
    my $off = 4 + 28;
    return undef if length($d) < $off + 7 * $cdwModulus * 4;
    my @v;
    for my $i (0 .. 6) {
        push @v, unpack('H*', reverse substr($d, $off + $i * $cdwModulus * 4, $cdwModulus * 4));
    }
    return ($idx, $v[5], $v[6]);
}

# Read the Pid= line of a media's setupt.ini: returns (rpc, suffix).
sub read_setupp {
    my ($path) = @_;
    open my $fh, '<', $path or return undef;
    my ($rpc, $suffix);
    while (my $line = <$fh>) {
        $line =~ s/\r?\n$//;
        if ($line =~ /^\s*Pid\s*=\s*(\S+)/i) {
            my $v = $1;
            if ($v =~ /^(\d{5})(.*)$/) { $rpc = $1; $suffix = $2; }
            last;
        }
    }
    close $fh;
    return defined $rpc ? ($rpc, $suffix) : ();
}

my ($count, $channel, $sequence, $upgrade, $set_id, $verify, $verify_key, $decode_key,
    $opt_file, $product, $list) = (1, 339, undef, 0, '00044', 0, undef, undef, undef, undef, 0);
while (@ARGV) {
    my $o = shift;
    if ($o eq '-n') { $count = shift }
    elsif ($o eq '-c') { $channel = shift }
    elsif ($o eq '-s') { $sequence = shift }
    elsif ($o eq '-u') { $upgrade = shift }
    elsif ($o eq '-k') { $set_id = shift }
    elsif ($o eq '-v') { $verify = 1 }
    elsif ($o eq '-V') { $verify_key = shift }
    elsif ($o eq '-d') { $decode_key = shift }
    elsif ($o eq '-f' || $o eq '--options') { $opt_file = shift }
    elsif ($o eq '-p' || $o eq '--product') { $product = shift }
    elsif ($o eq '-l' || $o eq '--list') { $list = 1 }
    elsif ($o eq '-h' || $o eq '--help') {
        print "Usage: $0 [-n COUNT] [-c CHANNEL] [-s SEQUENCE] [-u UPGRADE] [-k SET] [-v]\n";
        print "       $0 -V KEY [-k SET]\n";
        print "       $0 -d KEY [-k SET]\n";
        print "       $0 -f FILE [-p PRODUCT] [-n COUNT] [-v]\n";
        print "       $0 -f FILE -l\n";
        exit 0;
    } else { die "$0: unknown option $o\n" }
}

my $rpc = '55274';
if ($list && !defined $opt_file) {
    for my $id (sort keys %SETS) { printf "%s  %s\n", $id, $SETS{$id}{name} }
    exit 0;
}
if (defined $opt_file) {
    my ($order, $sec) = read_options($opt_file);
    my @products = grep { $_ ne 'defaults' } @$order;
    if ($list) {
        print "$_\n" for @products;
        exit 0;
    }
    my $name = defined $product ? $product : $products[0];
    die "$0: no product '$name' in $opt_file (have: @products)\n" unless exists $sec->{$name};
    my $p = $sec->{$name};
    my $def = $sec->{defaults} || {};
    my $dir = $opt_file; $dir =~ s{/[^/]*$}{}; $dir = '.' if $dir eq $opt_file;
    $set_id = $p->{set} if defined $p->{set};
    $channel = $p->{channel} if defined $p->{channel};
    $upgrade = $p->{upgrade} if defined $p->{upgrade};
    $rpc = $p->{rpc} if defined $p->{rpc};
    if (defined $p->{pub}) {
        my $pub = $p->{pub};
        $pub = "$def->{tree}/$pub" if defined $def->{tree} && $pub !~ m{^/};
        $pub = "$dir/$pub" unless $pub =~ m{^/};
        my ($idx, $kx, $ky) = read_pub($pub);
        if (defined $idx) {
            my $s = $SETS{$set_id};
            die "$0: $pub: key index $idx does not match set $set_id (dd $s->{dd})\n" if $idx != $s->{dd};
            die "$0: $pub: public key does not match set $set_id\n"
                unless lc($kx) eq lc($s->{kx}) && lc($ky) eq lc($s->{ky});
            print "  read $pub: key index $idx, public key matches set $set_id\n" if $verify;
        } else {
            warn "$0: $pub: cannot read the public key (using the built-in one)\n";
        }
    }
    if (defined $p->{setupp}) {
        my $sif = $p->{setupp};
        $sif = "$def->{cd}/$sif" if defined $def->{cd} && $sif !~ m{^/};
        $sif = "$dir/$sif" unless $sif =~ m{^/};
        my ($r, $suf) = read_setupp($sif);
        if (defined $r) {
            $rpc = $r;
            print "  read $sif: Pid=$r$suf\n" if $verify;
        } else {
            warn "$0: $sif: no Pid= line (using rpc $rpc)\n";
        }
    }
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

if (defined $decode_key) {
    my $n = unbase24($decode_key);
    die "$0: not a valid product key: $decode_key\n" unless defined $n;
    my $pData = $n->copy->band(0x7FFFFFFF)->numify;
    my $h = $n->copy->brsft(31)->band(0xFFFFFFF)->numify;
    my $s = $n->copy->brsft(59);
    my $serial = $pData >> 1;
    my $ch = int($serial / 1000000);
    my $seq = $serial % 1000000;
    my $up = $pData & 1;
    my $ok = verify_key($set, $decode_key);
    printf "channel %d, sequence %06d, upgrade %d, hash 0x%07x, signature %s (%s)\n",
        $ch, $seq, $up, $h, $s->as_hex, $ok ? "valid" : "invalid";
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
            $set->{name}, $pData, $h, $s->as_hex, product_id($set, $pData, $rpc);
    }
}
