# Makes the local server's TLS certificate for a manual install (the launcher does the same by itself on Play):
# mod\server\CSNZ_Server\bin\Data\Certs\server-cert.pem and server-key.pem, self-signed for "localhost", made on this PC
# and never shipped. Nothing happens if they're already there.
# Usage (no administrator rights needed):  powershell -ExecutionPolicy Bypass -File mod\tools\make_server_cert.ps1
$ErrorActionPreference = "Stop"
$dir = Join-Path $PSScriptRoot "..\server\CSNZ_Server\bin\Data\Certs"
$dir = [System.IO.Path]::GetFullPath($dir)
$cert = Join-Path $dir "server-cert.pem"
$key = Join-Path $dir "server-key.pem"
if ((Test-Path $cert) -and (Test-Path $key)) {
    Write-Host "The server's certificate is already there: $dir"
    exit 0
}
New-Item -ItemType Directory -Force -Path $dir | Out-Null

# the launcher's code (launcher\Core.cs, Certificates): the certificate and the key (PKCS#1) put together in DER
Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

public static class CsnzCert
{
    public static void Make(string certPath, string keyPath)
    {
        using (var rsa = new RSACryptoServiceProvider(2048))
        {
            System.IO.File.WriteAllText(certPath, Pem("CERTIFICATE", SelfSigned(rsa, DateTime.UtcNow.AddDays(-1), DateTime.UtcNow.AddYears(20))));
            System.IO.File.WriteAllText(keyPath, Pem("RSA PRIVATE KEY", Pkcs1(rsa.ExportParameters(true))));
        }
    }

    // put together by hand in DER, as the launcher does (no CertificateRequest: Wine Mono lacks it, #18, #189)
    static readonly byte[] Sha256WithRsa = { 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x0B, 0x05, 0x00 };
    static readonly byte[] RsaEncryption = { 0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00 };
    static readonly byte[] CommonName = { 0x06, 0x03, 0x55, 0x04, 0x03 };

    static byte[] SelfSigned(RSA rsa, DateTime notBefore, DateTime notAfter)
    {
        var pub = rsa.ExportParameters(false);
        var name = DerTag(0x30, DerTag(0x31, DerTag(0x30, CommonName.Concat(DerTag(0x0C, Encoding.UTF8.GetBytes("localhost"))).ToArray())));
        var serial = new byte[16];
        using (var rng = RandomNumberGenerator.Create())
            rng.GetBytes(serial);
        serial[0] &= 0x7F;
        serial[0] |= 0x40;
        var tbs = DerTag(0x30, Concat(
            DerTag(0xA0, DerInteger(new byte[] { 2 })),
            DerInteger(serial),
            DerTag(0x30, Sha256WithRsa),
            name,
            DerTag(0x30, Concat(DerTime(notBefore), DerTime(notAfter))),
            name,
            DerTag(0x30, Concat(
                DerTag(0x30, RsaEncryption),
                DerBitString(DerTag(0x30, Concat(DerInteger(pub.Modulus), DerInteger(pub.Exponent))))))));
        var signature = rsa.SignData(tbs, HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1);
        return DerTag(0x30, Concat(tbs, DerTag(0x30, Sha256WithRsa), DerBitString(signature)));
    }

    static byte[] DerTime(DateTime t)
    {
        var inv = System.Globalization.CultureInfo.InvariantCulture;
        return t.Year < 2050 ? DerTag(0x17, Encoding.ASCII.GetBytes(t.ToString("yyMMddHHmmss", inv) + "Z"))
                             : DerTag(0x18, Encoding.ASCII.GetBytes(t.ToString("yyyyMMddHHmmss", inv) + "Z"));
    }

    static byte[] DerBitString(byte[] bytes)
    {
        return DerTag(0x03, new byte[] { 0 }.Concat(bytes).ToArray());
    }

    static byte[] Concat(params byte[][] parts)
    {
        return parts.SelectMany(p => p).ToArray();
    }

    static string Pem(string label, byte[] der)
    {
        var b64 = Convert.ToBase64String(der);
        var sb = new StringBuilder("-----BEGIN " + label + "-----\n");
        for (int i = 0; i < b64.Length; i += 64)
            sb.Append(b64.Substring(i, Math.Min(64, b64.Length - i))).Append('\n');
        return sb.Append("-----END " + label + "-----\n").ToString();
    }

    static byte[] Pkcs1(RSAParameters k)
    {
        var body = new List<byte>();
        foreach (var part in new[] { new byte[] { 0 }, k.Modulus, k.Exponent, k.D, k.P, k.Q, k.DP, k.DQ, k.InverseQ })
            body.AddRange(DerInteger(part));
        return DerTag(0x30, body.ToArray());
    }

    static byte[] DerInteger(byte[] v)
    {
        int i = 0;
        while (i < v.Length - 1 && v[i] == 0)
            i++;
        var trimmed = v.Skip(i).ToArray();
        if ((trimmed[0] & 0x80) != 0)
            trimmed = new byte[] { 0 }.Concat(trimmed).ToArray();
        return DerTag(0x02, trimmed);
    }

    static byte[] DerTag(byte tag, byte[] content)
    {
        var len = new List<byte>();
        if (content.Length < 0x80)
            len.Add((byte)content.Length);
        else
        {
            var bytes = BitConverter.GetBytes(content.Length).Reverse().SkipWhile(b => b == 0).ToArray();
            len.Add((byte)(0x80 | bytes.Length));
            len.AddRange(bytes);
        }
        return new[] { tag }.Concat(len).Concat(content).ToArray();
    }
}
"@ -ReferencedAssemblies System.Core, System.Security

[CsnzCert]::Make($cert, $key)
Write-Host "Made the local server's certificate (self-signed, this PC only): $dir"
