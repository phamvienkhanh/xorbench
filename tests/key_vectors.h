#pragma once

// Khóa thử và kết quả do thư viện "cryptography" của Python tạo ra, dữ liệu là "XorBench".
// Dùng để chắc rằng các node đọc được kết quả của chương trình khác, không chỉ của chính mình.

inline const char* const rsaPrivate =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIIEvwIBADANBgkqhkiG9w0BAQEFAASCBKkwggSlAgEAAoIBAQDXMdPXcUJImG7R\n"
    "vAeYbf6atwTxF1CZ3sfgtku8JBaF6dj6CfA5eydDCn0mETZacubdWAX88/giA2B6\n"
    "CHpqcxt941Kw+Brab5X6MlBkelJ/tvVqYuWXfP1V2gGs0IFHvoYa7rs5vah6zghx\n"
    "ZcKcgwqxVMlxAw+Hj42fymYQ3gAMYadIQHwlwqlHeoqNNKNy3KCJO/oS1kbtWg/k\n"
    "7QOCVU08m4w5TGL01T5WHSp2LCJ3VkjYY44eSIWdLQVru+1h3JhZXsbgEdbd2suf\n"
    "+jSHZ745sGyOQqDuT9T+koyO54aQvWaRMh/UYhm/CYVlpqKE3y7k64oSeV/rJftK\n"
    "u+huGQmRAgMBAAECggEAGq6k86upalLsOrkzv+Szkv9qb3JSniGPav9veI6I9GXA\n"
    "b5BX5uisP5XHWrb7pE9m7L8DTw/5Dk6Y4ci3VQecuwk6sZKx0a/QSst+SFcab5eB\n"
    "6oUErrnit4hmeMUJopmvCxvavxgTEdcGGPljHgDpjH9U0txsSoS0LMHt0d2U5/Ph\n"
    "eYnPMaok9JoZaglE8GrkU56dtezpu42jZLFZv28OB+ZDvU2IjGCfiTuxJ8uMfy/a\n"
    "1AeaNZ6xejOb623TZbs9oNPROVBVXKnAfuAAOnXSquZVFSZqVe27+OxAc63I2tlV\n"
    "tCOL7ZZSUoU2hVnrDmsHFcQhxRkS9KzyTRolervOmQKBgQD4+PLIac4Ag5Td6Cqj\n"
    "3Om8fgD906ihUg8JbidAYe4ju19dQBURqjxMgXQxDukrzmzWYzsQRtNTJ/Oe675U\n"
    "2vtMl8Vk/hEG3Oq39TV3ZrmIKlZeu7pEoE1qkE7dBF/F8eGelgBacCLCyl25s8Kb\n"
    "UEqG+Djxyl+K/YSX46PbBt/+swKBgQDdRM3GBeJuNSbS4tP4WYeg3JM3lToiGFHt\n"
    "H9yOndNtFPqKeWWBv0ArbJiEWfHdDjeTei9qNS9JfZHsGz/akqRzYspGUBdpNPJv\n"
    "QqoNQkMQCylppAyA9t4gYEUHUB1g9Hrbp/wmQvi2Afr2pffs+87kAkVarzfCOQ27\n"
    "C3d9l5J4qwKBgQDx2muFsfoyV5/SHMjnGx9XQpPV/rkN1LfUslOg4EDEJy1RWYHe\n"
    "Ah/HNe3YBiMNsd3aONTUT+jTG7k1xM3EgmChm8FeBMwnfYzpHGNO1NQf6Piz1+ru\n"
    "5UWu4fYqDyi2EezY79/x+oJZ9NktHulJlKqBCDnQ74T2cKVQIws2JiyLrwKBgQCC\n"
    "1uma2+Xt5y4i65AOPdqua1/+MRakDJ99SSbhij/4M7yG34v/cfje9KMnOAyF+58v\n"
    "bMPW2MYyfbco12AlvirSNCuJ8lg1lOJ6mf/2QSVoukDtv9zI8bGdkW+gCGam60ou\n"
    "0yGN+nIZJgihiriVAL1xJEqgehXNmnEdFoW81UD+awKBgQCY842yRnqvxhoP03oa\n"
    "EQO9lg3BpPMJyulIo7V6FSweyDj6Wl3aI+SGtURY8hyMghxkuqjuyZ7O1HBwbivj\n"
    "ohGqLP84+NvOEO0Hap0PYHHoDgHZ/LxDpuEivCo/9/4Tcd9GJjnam7NYM0ruJudw\n"
    "DNDtwRcDvgpV5vWwZW6rptOdPw==\n"
    "-----END PRIVATE KEY-----\n";

inline const char* const rsaPublic =
    "-----BEGIN PUBLIC KEY-----\n"
    "MIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEA1zHT13FCSJhu0bwHmG3+\n"
    "mrcE8RdQmd7H4LZLvCQWhenY+gnwOXsnQwp9JhE2WnLm3VgF/PP4IgNgegh6anMb\n"
    "feNSsPga2m+V+jJQZHpSf7b1amLll3z9VdoBrNCBR76GGu67Ob2oes4IcWXCnIMK\n"
    "sVTJcQMPh4+Nn8pmEN4ADGGnSEB8JcKpR3qKjTSjctygiTv6EtZG7VoP5O0DglVN\n"
    "PJuMOUxi9NU+Vh0qdiwid1ZI2GOOHkiFnS0Fa7vtYdyYWV7G4BHW3drLn/o0h2e+\n"
    "ObBsjkKg7k/U/pKMjueGkL1mkTIf1GIZvwmFZaaihN8u5OuKEnlf6yX7SrvobhkJ\n"
    "kQIDAQAB\n"
    "-----END PUBLIC KEY-----\n";

// OAEP với SHA-256.
inline const char* const rsaOaep =
    "7b5664a5bc6e94609ac13910ca4ce478903cd2b4e43daee259036245b476dc7f4d8819e712f238f15317304c93a712bfd3e3"
    "cfb7c213a22bdb612e5faec82fb444beb106b0089bd2ebf8f685742d5f51e01a07133d6ad51a34a32921cc4a2ef54c61ce18"
    "b1a7fd3d948ec999f0fe549f124c579c79cbc288d09687ffb6560c822801bf3ef7f40c2bfe80525f289fda88495051a0ef59"
    "3f7672694aeedf50c18b4d74a816aab1f5959bb4e073628efdaa193871e1ea53ca11ecdf6a74bf8c63393f33acb3477cd553"
    "f44c05552a2b295150511c5cff443ecca8fbf5af0cc6098617657546fee1426a8eb5d0686705d066ae9f342a53fc8b1507f9"
    "6c6e6207bfbf";

// PSS với SHA-384, salt 20 byte (khác độ dài mà node tự dùng khi ký).
inline const char* const rsaPss =
    "52c422dc13ba80f5f37e58131e24e03dcf4040344c44c0754681705d6af876cd1ae1e1eba2596ec846adfef3b2dad19d963f"
    "e3fd0cf6c9ff965578fbc8db6ec24b29b1c0a40a1b3dbbaaa39265a98cf09043b12151ff9ebb44011f7c0f4c7d2b0502d2fe"
    "a5201daa9ae0828d572a516dfb84e77b7e0d6d2c7791fd84845c8eea825aee979715148ab042634583f302127722bf8ad7b7"
    "a46f837f5c2ca191da1d958a4db42b41049503223fcdb588aae3493b2eb21e9305517f4affac872a8efc37e98ca116e3c95f"
    "89f909604c7d9fd7123c23904ee69553eb99f99e762051e2348bfcd4e6e104ceb0a42514695a5c8103f2bf3e482d3772adda"
    "3c664f6dd899";

// PKCS#1 v1.5 với SHA-512: chữ ký luôn giống nhau.
inline const char* const rsaPkcs1 =
    "d21a2a8efb5e89979e0b3be7cec324036f5e2edda5910acc81f06b0c50b1449eb4e252fff470ac818b39f24ea500c61376f9"
    "dd0334b4922cb774ac9695ca8b8ffc1a922f426a88008416a9a2f17f5d52145bed893509ff37fd1cd00ec28cce1fe07a70f2"
    "0dae0785bb49ad93d1244e9ee6198f88d9ba0d38062207dbc2a192cbe7f44f80e116fda651a2a79a71427a70dcda9f482f3c"
    "e7a71df8b8010813a90360c50729d0d1b2f72570e1a95bd486791f82585790e711b6ee7c24c1fbb4ac20d738315c2aa223f3"
    "c783d03cbaf99aa75df1b6b65669b147db99b82a9b058e7fd9c6b82ead968a03767f0e4179b2c2c8834efbbe4b54686a2ff2"
    "8597e34da9db";

inline const char* const ecPrivate =
    "-----BEGIN PRIVATE KEY-----\n"
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgv6t8EUfI3Shrus7l\n"
    "Q8tgxzMyLyjrVQQdp3eSE2ZPVSChRANCAATGEeaYg4N/+Us3AF0kEtVFTEsBESp1\n"
    "c40+M81gQ7J5zjAXYrBoWcDhvdMJsUs51Kc/NrTjYp+U2AMsy8jK72ue\n"
    "-----END PRIVATE KEY-----\n";

inline const char* const ecPublic =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAExhHmmIODf/lLNwBdJBLVRUxLAREq\n"
    "dXONPjPNYEOyec4wF2KwaFnA4b3TCbFLOdSnPza042KflNgDLMvIyu9rng==\n"
    "-----END PUBLIC KEY-----\n";

inline const char* const ecPeerPublic =
    "-----BEGIN PUBLIC KEY-----\n"
    "MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEIyDfgIepjGm/Slne52zWSN2SaGTd\n"
    "cE+uqMfW+SdgNZvOzeXDBtLe1kE07MaW15TdBXigrV/llVKdg8aj4rAxbQ==\n"
    "-----END PUBLIC KEY-----\n";

// Khóa chung bắt đầu bằng byte 0: không được bỏ byte này.
inline const char* const ecSecret =
    "00ca800e14315ad1c57ce44438053833accb584df0583ccea2f243d8434a5c8e";

// ECDSA với SHA-256.
inline const char* const ecSignature =
    "3044022070572e45bffcfbac43a7d7df4b2f450d26d123254bdc963ff6a9124dbf9a085a0220486b50a436e28932708daf78"
    "3614b488475a2d2bdef4bf0f1f14cce17014a806";
