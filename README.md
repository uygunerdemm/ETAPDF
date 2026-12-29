# ETAPDF

🇹🇷 **Türkçe** | 🇬🇧 [English](README.en.md)

Sürüm 1.1.0 · [GPL-3.0-only](LICENSE)

## 📥 İndirme ve Kurulum

[![DEB Paketini İndir](https://img.shields.io/badge/DEB_Paketini_İndir-v1.1.0-2ea44f?style=for-the-badge&logo=debian&logoColor=white)](https://github.com/uygunerdemm/ETAPDF/releases/download/v1.1.0/ETAPDF_1.1.0-1_amd64.deb)

**[ETAPDF_1.1.0-1_amd64.deb](https://github.com/uygunerdemm/ETAPDF/releases/download/v1.1.0/ETAPDF_1.1.0-1_amd64.deb)**

Pardus ETAP ve Debian için 64 bit (amd64) kurulum paketi.

İndirdiğiniz `.deb` dosyasına çift tıklayarak paket yöneticisi üzerinden kurulumu gerçekleştirebilirsiniz.

[Tüm sürümleri görüntüle](https://github.com/uygunerdemm/ETAPDF/releases)

---

![ETAPDF’de açık bir geometri sorusu ve ekranın altındaki dokunmatik araç çubuğu](docs/etapdf-1.1.0.png)

## ETAPDF Hakkında

Tahtada tam ekrandan çıkmak için klavye takmak zorunda kalıyorduk. Bunun için PDF kontrollerini tam ekranda da görünür tutan ETAPDF’yi geliştirdim. Tek dokunuşla tam ekrandan çıkabilir, sayfa değiştirebilir veya bir soruyu büyütebilirsiniz.

ETAPDF, Pardus ETAP ve Debian için geliştirdiğim bağımsız bir projedir. Arayüz Türkçedir.

## Kaldığınız yerden devam edin

Bir PDF’yi 120. sayfada kapattıysanız yeniden açtığınızda **Baştan Başla** veya **Kaldığın Yerden Devam Et** seçeneğine dokunun. Belgeyi ilk kez açıyorsanız veya ilk sayfada bıraktıysanız soru gösterilmez.

ETAPDF yalnızca son görüntülenen sayfa numarasını bilgisayardaki kullanıcı hesabına kaydeder. Aynı hesabı kullanan öğretmenler bu kaydı paylaşır. Dosyanın adını veya konumunu değiştirirseniz ETAPDF onu yeni bir belge olarak açar. PDF dosyası değişmez.

## Sınıfta kullanım

- **PDF Aç** ile belgeyi açın. Araç çubuğunu **←** ile sola, **→** ile sağa, **↓** ile alta taşıyın.
- Sayfa sayacına dokunun. Açılan sayısal tuş takımında sayfa numarasını girip **Git** düğmesine dokunun.
- **+** ve **−** ile yakınlaştırma oranını değiştirin. **Sığdır** sayfanın tamamını gösterir. **Genişlik** sayfayı ekran genişliğine uyarlar. **Kilitle** kaydırmayı durdurur.
- **Ara** ile metin arayın ve vurgulanan sonuçlar arasında gezinin. Taranmış belgelerde arama için metin katmanı gerekir. **Klavye** düğmesi, kuruluysa ETA Klavye’yi açar.
- **Döndür** ile bir sayfayı veya tüm belgeyi 90° adımlarla döndürün. **Tamam** değişiklikleri o oturumda korur. **X** pencereyi açtığınızdan beri yaptığınız dönüşleri geri alır.

**Döndürülmüş PDF olarak kaydet** işlemi için qpdf gerekir. Orijinali korumak için farklı bir dosya adı seçin. Mevcut bir dosyanın üzerine yazmayı onaylarsanız o dosyanın içeriği değişir. Başarılı kayıttan sonra kaydedilen belge aynı sayfada ve aynı yakınlaştırma oranıyla açılır.

## Kaynak koddan derleme

Pardus ETAP veya Debian’da proje klasörünü uçbirimde açıp aşağıdaki komutları çalıştırın.

```bash
sudo apt install build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev qpdf
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/etapdf
```

Uygulama C++17, Qt 6 Widgets, Qt Concurrent ve Poppler Qt6 kullanır. ETA Klavye isteğe bağlıdır. Belirli bir dosyayı doğrudan açmak için `./build/etapdf "ders.pdf"` komutunu kullanabilirsiniz.

## Geri bildirim

Sorun bildirirken ETAPDF sürümünü, işletim sistemini, ekran çözünürlüğünü, dokunmatik ekran mı fare mi kullandığınızı ve sorunu oluşturan adımları belirtin. Ekran görüntüleri ve örnek belgelerdeki öğrenci bilgilerini paylaşmadan önce kaldırın.

## Geliştirici ve lisans

Erdem Uygun ([@uygunerdemm](https://github.com/uygunerdemm)). Yapay zekâ desteğiyle geliştirilmiştir.

[GNU Genel Kamu Lisansı, yalnızca sürüm 3](LICENSE) kapsamında lisanslanmıştır.
