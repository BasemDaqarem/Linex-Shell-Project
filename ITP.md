# كيف تقدّم طلب ITP لحزمة myshell في Debian

## ما هو الـ ITP؟

**ITP** اختصار لـ *Intent To Package*، يعني "نيّة تغليف". هو bug report بتفتحه على
نظام تتبّع الأخطاء في Debian، وبتعلن فيه إنك ناوي تضيف حزمة جديدة للأرشيف. الهدف منه:

- يعرف باقي المطورين إنك شغّال على الحزمة، فما حدا يشتغل عليها بنفس الوقت.
- يصير للحزمة رقم bug، وأول إدخال في `debian/changelog` بيسكّره بسطر `Closes:`.
  هذا اللي بيحل تحذير lintian الأخير: `initial-upload-closes-no-bugs`.

## قبل ما تبعث: انتبه

- **الطلب علني ودائم.** الـ bug بينحفظ للأبد على `bugs.debian.org` مع اسمك وإيميلك،
  وبتنبعث نسخة منه لقائمة `debian-devel` العامة.
- **هو تعهّد.** معناه إنك رح تصون الحزمة جوا Debian لفترة طويلة: تحدّثها، وترد على
  الـ bugs، وتصلّح مشاكل الأمان.
- **ممكن ما تلاقي sponsor.** Debian بيدوّر على برامج مفيدة لناس كثير ومصانة على المدى
  الطويل. shell تعليمي من مساق جامعي ممكن ما يقنع حدا يرفعه. هذا ما بيأثر على قيمة
  التعلّم ولا على المقابلة.

## الخطوة 1: ابعث الإيميل

ابعث الإيميل من إيميلك العادي.

**مهم:** لازم يكون **نص عادي (plain text)، مش HTML**. في Gmail: افتح رسالة جديدة،
اضغط على النقاط الثلاث (⋮) تحت، واختار **Plain text mode**.

**To:**

```
submit@bugs.debian.org
```

**Subject:**

```
ITP: myshell -- educational UNIX shell with redirection and background jobs
```

**نص الرسالة** (انسخه زي ما هو):

```
Package: wnpp
Severity: wishlist
Owner: Basem Daqarem <basemdaqarem1@gmail.com>
X-Debbugs-Cc: debian-devel@lists.debian.org

* Package name    : myshell
  Version         : 1.0
  Upstream Contact: Basem Daqarem <basemdaqarem1@gmail.com>
* URL             : https://github.com/BasemDaqarem/Shell
* License         : Expat
  Programming Lang: C
  Description     : educational UNIX shell with redirection and background jobs

myshell is a small command interpreter written in C as an operating
systems course project. It runs external programs and provides the
built-in commands cd, cat, clr, dir, echo, environ, help, pause, pwd
and quit. It supports input and output redirection with <, > and >>,
batch files, and background execution with &.

It is meant for students learning how a UNIX shell works: the code is
small enough to read in one sitting. I am the upstream author and will
maintain the package. I need a sponsor.
```

### شو معنى كل سطر

| السطر | المعنى |
|---|---|
| `Package: wnpp` | الـ bug مفتوح على الحزمة الوهمية `wnpp` (*Work-Needing and Prospective Packages*)، وهي المكان اللي بتنحط فيه طلبات الحزم الجديدة |
| `Severity: wishlist` | كل طلبات ITP درجتها `wishlist`، لأنها مش خلل في حزمة موجودة |
| `Owner:` | انت المسؤول عن الطلب |
| `X-Debbugs-Cc:` | بيبعث نسخة لقائمة `debian-devel`، عشان المطورين يشوفوا الطلب ويعلّقوا عليه |
| `* Package name` إلخ | معلومات الحزمة. `License: Expat` هو اسم MIT عند Debian |

**لازم** تكون السطور الأربعة الأولى (`Package:` و`Severity:` و`Owner:` و`X-Debbugs-Cc:`)
أول إشي في نص الرسالة، من غير أي كلام قبلها. نظام الـ bugs بيقرأها آلياً.

### طريقة بديلة: `reportbug`

إذا بدك تبعثه من سطر الأوامر في Ubuntu/WSL:

```bash
sudo apt install reportbug
reportbug --configure      # بيسأل عن اسمك وإيميلك وطريقة الإرسال (SMTP)
reportbug wnpp             # اختار ITP، وعبّي المعلومات
```

مع Gmail لازم تعمل **App Password** من إعدادات حساب Google، وتستخدمه في إعداد SMTP
(`smtp.gmail.com:587`). كلمة السر العادية ما بتزبط.

## الخطوة 2: استنّى الرقم

خلال دقائق بيوصلك رد من `owner@bugs.debian.org`. عنوانه بيكون زي:

```
Bug#1123456: Acknowledgement (ITP: myshell -- ...)
```

الرقم (`1123456` بهالمثال) هو رقم الـ ITP. صفحة الـ bug بتكون على:

```
https://bugs.debian.org/1123456
```

## الخطوة 3: حط الرقم في `debian/changelog`

عدّل السطر في `debian/changelog`:

```
  * Initial release.
```

وخليه:

```
  * Initial release. (Closes: #1123456)
```

بعدها ابنِ الحزمة من جديد وشغّل lintian (التفاصيل في `PACKAGING.md`، القسم 3):

```bash
dpkg-buildpackage -us -uc
lintian --profile debian --pedantic ../myshell_1.0-1_amd64.changes
```

تحذير `initial-upload-closes-no-bugs` رح يختفي، وما رح يضل ولا error ولا warning.

## الخطوة 4: لاقي sponsor

انت مش Debian Developer، فما بتقدر ترفع الحزمة بنفسك. الخطوات (مفصّلة في
`PACKAGING.md`، القسم 10):

1. اعمل حساب على **mentors.debian.net**، وارفع الحزمة بـ `dput mentors` بعد ما توقّعها
   بمفتاح GPG (`debuild -S`).
2. افتح bug من نوع **RFS** (*Request For Sponsorship*) على الحزمة الوهمية
   `sponsorship-requests`. فيه بتطلب من مطوّر يراجع الحزمة ويرفعها.
3. لما يرفعها الـ sponsor، بتستنّى في طابور **NEW**، لحد ما الـ FTP masters يتأكدوا من
   الترخيص والمحتوى.

## إذا غيّرت رأيك

إذا قررت ما تكمّل، سكّر الـ ITP، عشان ما يضل مفتوح على اسمك. ابعث إيميل لـ:

```
1123456-done@bugs.debian.org
```

(حط رقمك بدل `1123456`) واكتب فيه سبب الإغلاق، مثلاً:
`No longer intending to package this.`
