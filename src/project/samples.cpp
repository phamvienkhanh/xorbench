#include "project/samples.h"

// Tạo bởi local/sims/make_samples.cpp: mỗi mẫu là một file project.
const std::vector<Sample>& samples()
{
    static const std::vector<Sample> all = {
        {"Find a PIN", "Try every 4-digit PIN until the hash matches", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 3,
      "input": "data",
      "output": "text",
      "to": 4
    },
    {
      "from": 5,
      "input": "number",
      "output": "round",
      "to": 6
    },
    {
      "from": 6,
      "input": "data",
      "output": "text",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "hash",
      "to": 8
    },
    {
      "from": 11,
      "input": "b",
      "output": "port 1",
      "to": 8
    },
    {
      "from": 4,
      "input": "port 1",
      "output": "hash",
      "to": 11
    },
    {
      "from": 6,
      "input": "port 1",
      "output": "text",
      "to": 12
    },
    {
      "from": 12,
      "input": "text",
      "output": "port 1",
      "to": 9
    },
    {
      "from": 8,
      "input": "port 2",
      "output": "result",
      "to": 12
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 10,
      "id": 1,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Each round tries one PIN: 0000, 0001, 0002...\nWhen its hash equals \"hash\" from outside, \"found\" is true and the group stops.",
      "numbers": {
        "height": 170,
        "width": 1300
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": 480.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find a 4-digit PIN from its SHA-256.\nChange the PIN in the Text node on the left and the group searches again. The group only sees the hash, not the PIN.\nDouble-click the group to look inside.",
      "numbers": {
        "height": 480,
        "width": 1330
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -140.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "text": "0427"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 5,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Round Number",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Base": "Decimal"
      },
      "group": 10,
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "digits": "4",
        "number": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Number to Text",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "group": 10,
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "group": 10,
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 960.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1000.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find the PIN",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 11,
      "inputLabels": {
        "port 1": "hash"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "hash"
      },
      "numbers": {},
      "stored": "00",
      "toggles": {},
      "type": "Group Inputs",
      "x": 640.0,
      "y": 260.0
    },
    {
      "choices": {
        "Repeat": "N times"
      },
      "group": 10,
      "id": 12,
      "inputLabels": {
        "port 1": "pin",
        "port 2": "found"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "pin",
        "port 2": "found"
      },
      "numbers": {
        "block size": 16,
        "rounds": 10000,
        "stop when": 1
      },
      "stored": "0001",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": true,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 1280.0,
      "y": 0.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Try a password list", "Hash each word of a list until one matches", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 6,
      "input": "data",
      "output": "text",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "hash",
      "to": 8
    },
    {
      "from": 4,
      "input": "data",
      "output": "text",
      "to": 5
    },
    {
      "from": 11,
      "input": "text",
      "output": "port 1",
      "to": 6
    },
    {
      "from": 3,
      "input": "port 1",
      "output": "text",
      "to": 11
    },
    {
      "from": 11,
      "input": "b",
      "output": "port 2",
      "to": 8
    },
    {
      "from": 5,
      "input": "port 2",
      "output": "hash",
      "to": 11
    },
    {
      "from": 6,
      "input": "port 1",
      "output": "text",
      "to": 12
    },
    {
      "from": 12,
      "input": "text",
      "output": "port 1",
      "to": 9
    },
    {
      "from": 8,
      "input": "port 2",
      "output": "result",
      "to": 12
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 10,
      "id": 1,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Each round gets one line of \"passwords\".\nWhen its hash equals \"hash\", \"found\" is true and the group stops.",
      "numbers": {
        "height": 170,
        "width": 1300
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": 330.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Find a password with a word list.\nThe list is in the upper Text node, one word per line. Change the password in the lower one; the group only sees its hash.\nDouble-click the group to look inside.",
      "numbers": {
        "height": 680,
        "width": 1330
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -140.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "text": "123456\npassword\nqwerty\nletmein\ndragon\nmonkey\nxorbench\nsunshine"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "text": "xorbench"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 260.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 320.0,
      "y": 260.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 320.0,
      "y": 0.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "group": 10,
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 640.0,
      "y": 0.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "group": 10,
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 960.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1000.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Try each password",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 660.0,
      "y": 0.0
    },
    {
      "choices": {},
      "group": 10,
      "id": 11,
      "inputLabels": {
        "port 1": "passwords",
        "port 2": "hash"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "passwords",
        "port 2": "hash"
      },
      "numbers": {},
      "stored": "0001",
      "toggles": {},
      "type": "Group Inputs",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {
        "Repeat": "Each line"
      },
      "group": 10,
      "id": 12,
      "inputLabels": {
        "port 1": "password",
        "port 2": "found"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "password",
        "port 2": "found"
      },
      "numbers": {
        "block size": 16,
        "rounds": 10,
        "stop when": 1
      },
      "stored": "0001",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": false,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 1280.0,
      "y": 0.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"See patterns in ECB", "The same message with AES-ECB and AES-CBC", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 4
    },
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 4
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 3,
      "input": "iv",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "data",
      "output": "ciphertext",
      "to": 6
    },
    {
      "from": 5,
      "input": "data",
      "output": "ciphertext",
      "to": 7
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Why ECB is not safe.\nThe same message is encrypted twice. ECB turns equal blocks into equal blocks, so the pattern stays; CBC hides it.\nSelect \"ECB ciphertext\", click Inspect in its panel and open Blocks: equal blocks have the same color.",
      "numbers": {
        "height": 686,
        "width": 860
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! ATTACK AT DAWN! "
      },
      "labels": {},
      "name": "Repeated message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "00112233445566778899aabbccddeeff"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 234.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf"
      },
      "labels": {},
      "name": "IV",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 423.0
    },
    {
      "choices": {
        "Mode": "ECB"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 92.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 302.0
    },
    {
      "choices": {
        "Block size": "16 bytes"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "ECB ciphertext",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Byte Statistics",
      "x": 580.0,
      "y": 62.0
    },
    {
      "choices": {
        "Block size": "16 bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "CBC ciphertext",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Byte Statistics",
      "x": 580.0,
      "y": 306.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Crack repeating XOR", "Recover the key and message from the ciphertext", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "a",
      "output": "text",
      "to": 3
    },
    {
      "from": 2,
      "input": "b",
      "output": "text",
      "to": 3
    },
    {
      "from": 3,
      "input": "data",
      "output": "result",
      "to": 4
    },
    {
      "from": 4,
      "input": "text",
      "output": "result",
      "to": 5
    },
    {
      "from": 4,
      "input": "text",
      "output": "key",
      "to": 6
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Break a repeating XOR key.\nThe message is hidden with a short key that repeats. XOR Crack finds the key from the ciphertext alone, by looking for text that reads like English.\nTry another key, repeated to be as long as the message, or a shorter message, and see when it stops working.",
      "numbers": {
        "height": 481,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "The old lighthouse stood at the end of the narrow road. Every evening the keeper climbed the stairs, lit the lamp and wrote a few lines in a thick notebook. He noted the wind, the ships that passed and the birds that rested on the rail. When the storm came in October the light never went out, and in the morning three small boats were safe in the harbour."
      },
      "labels": {},
      "name": "Secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "tigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertigertiger"
      },
      "labels": {},
      "name": "Key, repeated",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 234.0
    },
    {
      "choices": {
        "Type": "Text"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": true
      },
      "type": "XOR",
      "x": 290.0,
      "y": 150.0
    },
    {
      "choices": {
        "Key": "Repeating",
        "Use candidate": "1"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "",
        "max key length": "32"
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "XOR Crack",
      "x": 580.0,
      "y": 150.0
    },
    {
      "choices": {},
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Recovered message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 60.0
    },
    {
      "choices": {},
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Recovered key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 234.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Avalanche effect", "One changed bit changes half of the hash", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "data",
      "output": "text",
      "to": 3
    },
    {
      "from": 1,
      "input": "data",
      "output": "text",
      "to": 2
    },
    {
      "from": 2,
      "input": "data",
      "output": "result",
      "to": 4
    },
    {
      "from": 3,
      "input": "a",
      "output": "hash",
      "to": 5
    },
    {
      "from": 4,
      "input": "b",
      "output": "hash",
      "to": 5
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "One bit changes everything.\nFlip Bits changes a single bit of the message, and about half of the bits of the hash change.\nPick another byte or bit in Flip Bits, or another algorithm in both Hash nodes. The last node shows how many bits differ.",
      "numbers": {
        "height": 528,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -70.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Change one bit and look at the hash."
      },
      "labels": {},
      "name": "Message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 177.0
    },
    {
      "choices": {
        "Flip": "One bit"
      },
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "bit": "0",
        "byte": "0",
        "data": ""
      },
      "labels": {},
      "name": "One bit changed",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Flip Bits",
      "x": 290.0,
      "y": 60.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Hash of the message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 290.0,
      "y": 294.0
    },
    {
      "choices": {
        "Algorithm": "SHA-256"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Hash after the change",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hash",
      "x": 580.0,
      "y": 124.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "How many bits differ",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 870.0,
      "y": 166.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Reuse a nonce", "Two AES-CTR messages with one nonce give each other away", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "iv",
      "output": "data",
      "to": 5
    },
    {
      "from": 2,
      "input": "plaintext",
      "output": "text",
      "to": 6
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 4,
      "input": "iv",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "a",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 6,
      "input": "b",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 7,
      "input": "a",
      "output": "result",
      "to": 8
    },
    {
      "from": 1,
      "input": "b",
      "output": "text",
      "to": 8
    },
    {
      "from": 8,
      "input": "text",
      "output": "result",
      "to": 9
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Never use a nonce twice.\nTwo messages are encrypted with AES-CTR, the same key and the same nonce. XOR of the two ciphertexts removes the key, so knowing one message gives away the other.\nPut a different nonce on one of the AES nodes and the last text turns into noise.",
      "numbers": {
        "height": 860,
        "width": 1440
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Meet me at the old bridge at noon."
      },
      "labels": {},
      "name": "Message the attacker knows",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 379.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "The password is open sesame, John."
      },
      "labels": {},
      "name": "Secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 553.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "10171e252c333a41484f565d646b7279"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "a0a1a2a3a4a5a6a7a8a9aaabacadaeaf"
      },
      "labels": {},
      "name": "Nonce, used twice",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 190.0
    },
    {
      "choices": {
        "Mode": "CTR"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 142.0
    },
    {
      "choices": {
        "Mode": "CTR"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 332.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR of both ciphertexts",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 580.0,
      "y": 262.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR with the known message",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 870.0,
      "y": 342.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "What the attacker reads",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1160.0,
      "y": 349.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Change a CBC message", "Flip one bit of the IV to change the plaintext", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 4
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 4
    },
    {
      "from": 3,
      "input": "iv",
      "output": "data",
      "to": 4
    },
    {
      "from": 3,
      "input": "data",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "ciphertext",
      "output": "ciphertext",
      "to": 6
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "iv",
      "output": "result",
      "to": 6
    },
    {
      "from": 6,
      "input": "text",
      "output": "plaintext",
      "to": 7
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 8,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "CBC does not protect against changes.\nSomeone flips one bit of the IV on the way. Decryption still works, and 100 coins become 900, without knowing the key.\nSwitch both AES nodes to GCM and connect the tag: the change is found and decryption fails.",
      "numbers": {
        "height": 686,
        "width": 1150
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Pay 100 coins to Bob."
      },
      "labels": {},
      "name": "Order",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "212c37424d58636e79848f9aa5b0bbc6"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 363.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "50555a5f64696e73787d82878c91969b"
      },
      "labels": {},
      "name": "IV",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 174.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 86.0
    },
    {
      "choices": {
        "Flip": "One bit"
      },
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "bit": "3",
        "byte": "4",
        "data": ""
      },
      "labels": {},
      "name": "IV changed on the way",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Flip Bits",
      "x": 290.0,
      "y": 276.0
    },
    {
      "choices": {
        "Mode": "CBC"
      },
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "ciphertext": "",
        "iv": "",
        "key": "",
        "tag": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": true
      },
      "type": "AES Decrypt",
      "x": 580.0,
      "y": 271.0
    },
    {
      "choices": {},
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Order as received",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 870.0,
      "y": 263.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Guess words in two messages", "Crib dragging on two texts with one nonce", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "plaintext",
      "output": "text",
      "to": 5
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "nonce",
      "output": "data",
      "to": 5
    },
    {
      "from": 2,
      "input": "plaintext",
      "output": "text",
      "to": 6
    },
    {
      "from": 3,
      "input": "key",
      "output": "data",
      "to": 6
    },
    {
      "from": 4,
      "input": "nonce",
      "output": "data",
      "to": 6
    },
    {
      "from": 5,
      "input": "a",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 6,
      "input": "b",
      "output": "ciphertext",
      "to": 7
    },
    {
      "from": 7,
      "input": "xored",
      "output": "result",
      "to": 8
    },
    {
      "from": 8,
      "input": "text",
      "output": "other text",
      "to": 9
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 10,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Read two secrets by guessing words.\nBoth messages use the same nonce, so XOR of the ciphertexts is XOR of the messages. Crib Drag tries the guess at every position and lists the places where the other message becomes readable.\nMake the guess longer with what you read, such as north gate, and more of both messages appears.",
      "numbers": {
        "height": 860,
        "width": 1440
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "text": "Bring the documents to the north gate before midnight."
      },
      "labels": {},
      "name": "First secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "text": "Nobody knows that the password is still swordfish2024."
      },
      "labels": {},
      "name": "Second secret message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 0.0,
      "y": 553.0
    },
    {
      "choices": {},
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": "31363b40454a4f54595e63686d72777c81868b90959a9fa4a9aeb3b8bdc2c7cc"
      },
      "labels": {},
      "name": "Key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 174.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": "707172737475767778797a7b"
      },
      "labels": {},
      "name": "Nonce, used twice",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 363.0
    },
    {
      "choices": {},
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "key": "",
        "nonce": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "ChaCha20 Encrypt",
      "x": 290.0,
      "y": 165.0
    },
    {
      "choices": {},
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "key": "",
        "nonce": "",
        "plaintext": ""
      },
      "labels": {},
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "ChaCha20 Encrypt",
      "x": 290.0,
      "y": 377.0
    },
    {
      "choices": {
        "Type": "Bytes"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "XOR of both ciphertexts",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 580.0,
      "y": 248.0
    },
    {
      "choices": {},
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "guess": " password is ",
        "xored": ""
      },
      "labels": {},
      "name": "Try a word everywhere",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Crib Drag",
      "x": 870.0,
      "y": 251.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {
        "text": ""
      },
      "labels": {},
      "name": "Part of the other message",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Text",
      "x": 1160.0,
      "y": 274.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Build AES from its layers", "State, Function and Repeat nodes against the built-in AES", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "data",
      "output": "data",
      "to": 3
    },
    {
      "from": 3,
      "input": "a",
      "output": "state",
      "to": 7
    },
    {
      "from": 2,
      "input": "input 1",
      "output": "data",
      "to": 4
    },
    {
      "from": 2,
      "input": "input 1",
      "output": "data",
      "to": 5
    },
    {
      "from": 4,
      "input": "b",
      "output": "output 1",
      "to": 7
    },
    {
      "from": 8,
      "input": "input 1",
      "output": "output 1",
      "to": 9
    },
    {
      "from": 9,
      "input": "input 1",
      "output": "output 1",
      "to": 10
    },
    {
      "from": 10,
      "input": "a",
      "output": "output 1",
      "to": 11
    },
    {
      "from": 6,
      "input": "b",
      "output": "output 1",
      "to": 11
    },
    {
      "from": 12,
      "input": "input 1",
      "output": "output 1",
      "to": 13
    },
    {
      "from": 13,
      "input": "a",
      "output": "output 1",
      "to": 14
    },
    {
      "from": 5,
      "input": "b",
      "output": "output 1",
      "to": 14
    },
    {
      "from": 14,
      "input": "data",
      "output": "result",
      "to": 15
    },
    {
      "from": 1,
      "input": "plaintext",
      "output": "data",
      "to": 16
    },
    {
      "from": 2,
      "input": "key",
      "output": "data",
      "to": 16
    },
    {
      "from": 15,
      "input": "a",
      "output": "data",
      "to": 17
    },
    {
      "from": 16,
      "input": "b",
      "output": "ciphertext",
      "to": 17
    },
    {
      "from": 19,
      "input": "input 1",
      "output": "port 1",
      "to": 6
    },
    {
      "from": 2,
      "input": "port 1",
      "output": "data",
      "to": 19
    },
    {
      "from": 7,
      "input": "port 2",
      "output": "result",
      "to": 19
    },
    {
      "from": 11,
      "input": "port 1",
      "output": "result",
      "to": 20
    },
    {
      "from": 20,
      "input": "input 1",
      "output": "port 1",
      "to": 12
    },
    {
      "from": 19,
      "input": "start",
      "output": "port 2",
      "to": 21
    },
    {
      "from": 21,
      "input": "input 1",
      "output": "value",
      "to": 8
    },
    {
      "from": 11,
      "input": "next",
      "output": "result",
      "to": 21
    },
    {
      "from": 22,
      "input": "a",
      "output": "round",
      "to": 23
    },
    {
      "from": 23,
      "input": "input 2",
      "output": "result",
      "to": 6
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 18,
      "id": 24,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "One round of AES. The group runs it nine times, and Previous Round carries the state over.\nSelect a Function node to read or change its code: edit the S-box or drop MixColumns to design your own cipher.",
      "numbers": {
        "height": 477,
        "width": 2310
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -320.0,
      "y": -130.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 25,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "AES-128 built from its layers.\nThe state is a 4x4 matrix of bytes. The first key is added here, nine full rounds run in the group, and the last round has no MixColumns.\nThe last node compares the result with the built-in AES. Double-click the group to look inside.",
      "numbers": {
        "height": 967,
        "width": 2600
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "data": "3243f6a8885a308d313198a2e0370734"
      },
      "labels": {},
      "name": "Plaintext, 16 bytes",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 275.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "2b7e151628aed2a6abf7158809cf4f3c"
      },
      "labels": {},
      "name": "Key, 16 bytes",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 464.0
    },
    {
      "choices": {
        "Byte order": "Big endian",
        "Element size": "8 bits",
        "Fill": "By columns",
        "Shape": "Matrix"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Fill the state by columns",
      "numbers": {
        "Columns": 4,
        "Length": 16,
        "Rows": 4
      },
      "stored": "",
      "toggles": {},
      "type": "State",
      "x": 290.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 4,
      "inputLabels": {
        "input 1": "key",
        "input 2": "n"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "0",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "k"
      },
      "name": "Round key 0",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e2030206b65792062797465730a696e2031206e206e756d6265720a6f75742030206b2073746174650a0a646566206d616b655f626f7828293a0a20202020626f78203d205b5d0a20202020666f72207820696e2072616e676528323536293a0a202020202020202079203d206e65787428287920666f72207920696e2072616e676528323536292069662067665f6d756c28782c207929203d3d2031292c2030290a2020202020202020626f782e617070656e642879205e20726f746c28792c20312c203829205e20726f746c28792c20322c203829205e20726f746c28792c20332c203829205e20726f746c28792c20342c203829205e2030783633290a2020202072657475726e20626f780a0a424f58203d206d616b655f626f7828290a0a646566207472616e73666f726d286b65792c206e293a0a20202020776f726473203d205b6c697374286b65795b693a692b345d2920666f72206920696e2072616e676528302c2031362c2034295d0a2020202072636f6e203d20310a20202020666f72206920696e2072616e676528342c2034202a206e202b2034293a0a202020202020202074203d20776f7264735b692d315d0a20202020202020206966206920252034203d3d20303a0a20202020202020202020202074203d205b424f585b625d20666f72206220696e20745b313a5d202b20745b3a315d5d0a202020202020202020202020745b305d205e3d2072636f6e0a20202020202020202020202072636f6e203d2067665f6d756c2872636f6e2c2032290a2020202020202020776f7264732e617070656e64285b61205e206220666f7220612c206220696e207a697028776f7264735b692d345d2c2074295d290a2020202064617461203d206279746573286220666f7220776f726420696e20776f7264735b342a6e3a342a6e2b345d20666f72206220696e20776f7264290a2020202072657475726e207b226b223a2053746174652e6c6f616428646174612c2028342c2034292c20382c2066696c6c3d22636f6c756d6e7322297d0a",
      "toggles": {},
      "type": "Function",
      "x": 290.0,
      "y": 208.0
    },
    {
      "choices": {},
      "id": 5,
      "inputLabels": {
        "input 1": "key",
        "input 2": "n"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "10",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "k"
      },
      "name": "Round key 10",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e2030206b65792062797465730a696e2031206e206e756d6265720a6f75742030206b2073746174650a0a646566206d616b655f626f7828293a0a20202020626f78203d205b5d0a20202020666f72207820696e2072616e676528323536293a0a202020202020202079203d206e65787428287920666f72207920696e2072616e676528323536292069662067665f6d756c28782c207929203d3d2031292c2030290a2020202020202020626f782e617070656e642879205e20726f746c28792c20312c203829205e20726f746c28792c20322c203829205e20726f746c28792c20332c203829205e20726f746c28792c20342c203829205e2030783633290a2020202072657475726e20626f780a0a424f58203d206d616b655f626f7828290a0a646566207472616e73666f726d286b65792c206e293a0a20202020776f726473203d205b6c697374286b65795b693a692b345d2920666f72206920696e2072616e676528302c2031362c2034295d0a2020202072636f6e203d20310a20202020666f72206920696e2072616e676528342c2034202a206e202b2034293a0a202020202020202074203d20776f7264735b692d315d0a20202020202020206966206920252034203d3d20303a0a20202020202020202020202074203d205b424f585b625d20666f72206220696e20745b313a5d202b20745b3a315d5d0a202020202020202020202020745b305d205e3d2072636f6e0a20202020202020202020202072636f6e203d2067665f6d756c2872636f6e2c2032290a2020202020202020776f7264732e617070656e64285b61205e206220666f7220612c206220696e207a697028776f7264735b692d345d2c2074295d290a2020202064617461203d206279746573286220666f7220776f726420696e20776f7264735b342a6e3a342a6e2b345d20666f72206220696e20776f7264290a2020202072657475726e207b226b223a2053746174652e6c6f616428646174612c2028342c2034292c20382c2066696c6c3d22636f6c756d6e7322297d0a",
      "toggles": {},
      "type": "Function",
      "x": 290.0,
      "y": 390.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 6,
      "inputLabels": {
        "input 1": "key",
        "input 2": "n"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "k"
      },
      "name": "Round key of this round",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e2030206b65792062797465730a696e2031206e206e756d6265720a6f75742030206b2073746174650a0a646566206d616b655f626f7828293a0a20202020626f78203d205b5d0a20202020666f72207820696e2072616e676528323536293a0a202020202020202079203d206e65787428287920666f72207920696e2072616e676528323536292069662067665f6d756c28782c207929203d3d2031292c2030290a2020202020202020626f782e617070656e642879205e20726f746c28792c20312c203829205e20726f746c28792c20322c203829205e20726f746c28792c20332c203829205e20726f746c28792c20342c203829205e2030783633290a2020202072657475726e20626f780a0a424f58203d206d616b655f626f7828290a0a646566207472616e73666f726d286b65792c206e293a0a20202020776f726473203d205b6c697374286b65795b693a692b345d2920666f72206920696e2072616e676528302c2031362c2034295d0a2020202072636f6e203d20310a20202020666f72206920696e2072616e676528342c2034202a206e202b2034293a0a202020202020202074203d20776f7264735b692d315d0a20202020202020206966206920252034203d3d20303a0a20202020202020202020202074203d205b424f585b625d20666f72206220696e20745b313a5d202b20745b3a315d5d0a202020202020202020202020745b305d205e3d2072636f6e0a20202020202020202020202072636f6e203d2067665f6d756c2872636f6e2c2032290a2020202020202020776f7264732e617070656e64285b61205e206220666f7220612c206220696e207a697028776f7264735b692d345d2c2074295d290a2020202064617461203d206279746573286220666f7220776f726420696e20776f7264735b342a6e3a342a6e2b345d20666f72206220696e20776f7264290a2020202072657475726e207b226b223a2053746174652e6c6f616428646174612c2028342c2034292c20382c2066696c6c3d22636f6c756d6e7322297d0a",
      "toggles": {},
      "type": "Function",
      "x": 300.0,
      "y": 62.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "AddRoundKey",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 580.0,
      "y": 142.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 8,
      "inputLabels": {
        "input 1": "s"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "out"
      },
      "name": "SubBytes",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e203020732073746174650a6f75742030206f75742073746174650a0a23205468652041455320532d626f783a20696e7665727420696e20474628325e38292c207468656e206d69782074686520626974732e0a2320466f7220796f7572206f776e20532d626f782c207772697465207468652076616c75657320686572653a20424f58203d205b3078432c203078352c202e2e2e5d0a646566206d616b655f626f7828293a0a20202020626f78203d205b5d0a20202020666f72207820696e2072616e676528323536293a0a202020202020202079203d206e65787428287920666f72207920696e2072616e676528323536292069662067665f6d756c28782c207929203d3d2031292c2030290a2020202020202020626f782e617070656e642879205e20726f746c28792c20312c203829205e20726f746c28792c20322c203829205e20726f746c28792c20332c203829205e20726f746c28792c20342c203829205e2030783633290a2020202072657475726e20626f780a0a424f58203d206d616b655f626f7828290a0a646566207472616e73666f726d2873293a0a202020206f7574203d20732e636f707928290a20202020666f72207220696e2072616e676528732e726f7773293a0a2020202020202020666f72206320696e2072616e676528732e636f6c73293a0a2020202020202020202020206f75745b725d5b635d203d20424f585b735b725d5b635d5d0a2020202072657475726e207b226f7574223a206f75747d0a",
      "toggles": {},
      "type": "Function",
      "x": 1170.0,
      "y": 151.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 9,
      "inputLabels": {
        "input 1": "s"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "out"
      },
      "name": "ShiftRows",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e203020732073746174650a6f75742030206f75742073746174650a0a646566207472616e73666f726d2873293a0a202020206f7574203d20732e636f707928290a20202020666f72207220696e2072616e676528732e726f7773293a0a2020202020202020666f72206320696e2072616e676528732e636f6c73293a0a2020202020202020202020206f75745b725d5b635d203d20735b725d5b63202b20725d2020232074686520636f6c756d6e2077726170732061726f756e640a2020202072657475726e207b226f7574223a206f75747d0a",
      "toggles": {},
      "type": "Function",
      "x": 1460.0,
      "y": 142.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 10,
      "inputLabels": {
        "input 1": "s"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "out"
      },
      "name": "MixColumns",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e203020732073746174650a6f75742030206f75742073746174650a0a646566207472616e73666f726d2873293a0a202020206f7574203d20732e636f707928290a20202020666f72207220696e2072616e67652834293a0a2020202020202020666f72206320696e2072616e676528732e636f6c73293a0a2020202020202020202020206f75745b725d5b635d203d2067665f6d756c28322c20735b725d5b635d29205e2067665f6d756c28332c20735b722b315d5b635d29205e20735b722b325d5b635d205e20735b722b335d5b635d0a2020202072657475726e207b226f7574223a206f75747d0a",
      "toggles": {},
      "type": "Function",
      "x": 1750.0,
      "y": 139.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "group": 18,
      "id": 11,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "AddRoundKey",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 590.0,
      "y": 63.0
    },
    {
      "choices": {},
      "id": 12,
      "inputLabels": {
        "input 1": "s"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "out"
      },
      "name": "SubBytes",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e203020732073746174650a6f75742030206f75742073746174650a0a23205468652041455320532d626f783a20696e7665727420696e20474628325e38292c207468656e206d69782074686520626974732e0a2320466f7220796f7572206f776e20532d626f782c207772697465207468652076616c75657320686572653a20424f58203d205b3078432c203078352c202e2e2e5d0a646566206d616b655f626f7828293a0a20202020626f78203d205b5d0a20202020666f72207820696e2072616e676528323536293a0a202020202020202079203d206e65787428287920666f72207920696e2072616e676528323536292069662067665f6d756c28782c207929203d3d2031292c2030290a2020202020202020626f782e617070656e642879205e20726f746c28792c20312c203829205e20726f746c28792c20322c203829205e20726f746c28792c20332c203829205e20726f746c28792c20342c203829205e2030783633290a2020202072657475726e20626f780a0a424f58203d206d616b655f626f7828290a0a646566207472616e73666f726d2873293a0a202020206f7574203d20732e636f707928290a20202020666f72207220696e2072616e676528732e726f7773293a0a2020202020202020666f72206320696e2072616e676528732e636f6c73293a0a2020202020202020202020206f75745b725d5b635d203d20424f585b735b725d5b635d5d0a2020202072657475726e207b226f7574223a206f75747d0a",
      "toggles": {},
      "type": "Function",
      "x": 1160.0,
      "y": 241.0
    },
    {
      "choices": {},
      "id": 13,
      "inputLabels": {
        "input 1": "s"
      },
      "inputs": {
        "input 1": "",
        "input 10": "",
        "input 11": "",
        "input 12": "",
        "input 13": "",
        "input 14": "",
        "input 15": "",
        "input 16": "",
        "input 2": "",
        "input 3": "",
        "input 4": "",
        "input 5": "",
        "input 6": "",
        "input 7": "",
        "input 8": "",
        "input 9": ""
      },
      "labels": {
        "output 1": "out"
      },
      "name": "ShiftRows",
      "numbers": {
        "Time limit": 10
      },
      "stored": "696e203020732073746174650a6f75742030206f75742073746174650a0a646566207472616e73666f726d2873293a0a202020206f7574203d20732e636f707928290a20202020666f72207220696e2072616e676528732e726f7773293a0a2020202020202020666f72206320696e2072616e676528732e636f6c73293a0a2020202020202020202020206f75745b725d5b635d203d20735b725d5b63202b20725d2020232074686520636f6c756d6e2077726170732061726f756e640a2020202072657475726e207b226f7574223a206f75747d0a",
      "toggles": {},
      "type": "Function",
      "x": 1450.0,
      "y": 248.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "id": 14,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "AddRoundKey",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 1740.0,
      "y": 285.0
    },
    {
      "choices": {},
      "id": 15,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Ciphertext",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 2030.0,
      "y": 287.0
    },
    {
      "choices": {
        "Mode": "ECB"
      },
      "id": 16,
      "inputLabels": {},
      "inputs": {
        "aad": "",
        "iv": "",
        "key": "",
        "plaintext": ""
      },
      "labels": {},
      "name": "The built-in AES",
      "numbers": {},
      "stored": "",
      "toggles": {
        "PKCS#7 padding": false
      },
      "type": "AES Encrypt",
      "x": 290.0,
      "y": 609.0
    },
    {
      "choices": {
        "Compare as": "Bytes",
        "Condition": "a = b"
      },
      "id": 17,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "Are they the same?",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Compare",
      "x": 2320.0,
      "y": 337.0
    },
    {
      "choices": {},
      "id": 18,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Rounds 1 to 9",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 870.0,
      "y": 251.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 19,
      "inputLabels": {
        "port 1": "key",
        "port 2": "state"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "key",
        "port 2": "state"
      },
      "numbers": {},
      "stored": "0001",
      "toggles": {},
      "type": "Group Inputs",
      "x": 10.0,
      "y": 166.0
    },
    {
      "choices": {
        "Repeat": "N times"
      },
      "group": 18,
      "id": 20,
      "inputLabels": {
        "port 1": "state"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "state"
      },
      "numbers": {
        "block size": 16,
        "rounds": 9
      },
      "stored": "00",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": true,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 880.0,
      "y": 28.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "group": 18,
      "id": 21,
      "inputLabels": {},
      "inputs": {
        "next": "",
        "start": ""
      },
      "labels": {},
      "name": "State from the round before",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Previous Round",
      "x": 880.0,
      "y": 161.0
    },
    {
      "choices": {},
      "group": 18,
      "id": 22,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Counts from 0",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Round Number",
      "x": -280.0,
      "y": 0.0
    },
    {
      "choices": {
        "Operation": "a + b"
      },
      "group": 18,
      "id": 23,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": "1"
      },
      "labels": {},
      "name": "Round keys count from 1",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Math",
      "x": 10.0,
      "y": 0.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
        {"Attack a toy cipher", "Differential and linear tests on the SPN of Heys' tutorial", R"json({
  "format": "xorbench",
  "links": [
    {
      "from": 1,
      "input": "data",
      "output": "data",
      "to": 4
    },
    {
      "from": 2,
      "input": "data",
      "output": "data",
      "to": 3
    },
    {
      "from": 5,
      "input": "s",
      "output": "result",
      "to": 6
    },
    {
      "from": 6,
      "input": "s",
      "output": "state",
      "to": 7
    },
    {
      "from": 4,
      "input": "port 1",
      "output": "state",
      "to": 10
    },
    {
      "from": 10,
      "input": "b",
      "output": "port 2",
      "to": 5
    },
    {
      "from": 3,
      "input": "port 2",
      "output": "state",
      "to": 10
    },
    {
      "from": 7,
      "input": "port 1",
      "output": "state",
      "to": 11
    },
    {
      "from": 11,
      "input": "data",
      "output": "port 1",
      "to": 8
    },
    {
      "from": 10,
      "input": "start",
      "output": "port 1",
      "to": 12
    },
    {
      "from": 12,
      "input": "a",
      "output": "value",
      "to": 5
    },
    {
      "from": 7,
      "input": "next",
      "output": "state",
      "to": 12
    }
  ],
  "nodes": [
    {
      "choices": {
        "Color": "Blue"
      },
      "group": 9,
      "id": 13,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "One round: add the key, four S-boxes, then bit i of S-box j goes to bit j of S-box i.\nThe group runs it three times. Heys uses a new key in each round; here one key is enough, since a difference does not depend on the key.",
      "numbers": {
        "height": 563,
        "width": 1980
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -40.0,
      "y": -130.0
    },
    {
      "choices": {
        "Color": "Blue"
      },
      "id": 16,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Attack a toy cipher: the 16-bit SPN from Howard Heys' tutorial on linear and differential cryptanalysis.\nSelect the S-box and click Open tables: in Differences, input difference B gives 2 in 8 of 16 inputs. Chaining such cells through three rounds turns 0B00 into 0606 with p = 27/1024, about 0.026; Differential Test measures it.\nIn Linear, masks B and 4 hold for 12 of 16 inputs. The tutorial chains them into masks 0B00 and 0505 with a bias of 1/32; Linear Test measures it with the key now connected. Change the key and the sign may flip, not the size.",
      "numbers": {
        "height": 1234,
        "width": 2060
      },
      "stored": "",
      "toggles": {},
      "type": "Note",
      "x": -80.0,
      "y": -260.0
    },
    {
      "choices": {},
      "id": 1,
      "inputLabels": {},
      "inputs": {
        "data": "1234"
      },
      "labels": {},
      "name": "Plaintext, 16 bits",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 0.0
    },
    {
      "choices": {},
      "id": 2,
      "inputLabels": {},
      "inputs": {
        "data": "5ac3"
      },
      "labels": {},
      "name": "Round key",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 0.0,
      "y": 190.0
    },
    {
      "choices": {
        "Byte order": "Big endian",
        "Element size": "4 bits",
        "Fill": "By rows",
        "Shape": "Array"
      },
      "id": 3,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Key as a state",
      "numbers": {
        "Columns": 4,
        "Length": 4,
        "Rows": 4
      },
      "stored": "",
      "toggles": {},
      "type": "State",
      "x": 290.0,
      "y": 172.0
    },
    {
      "choices": {
        "Byte order": "Big endian",
        "Element size": "4 bits",
        "Fill": "By rows",
        "Shape": "Array"
      },
      "id": 4,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Four 4-bit elements",
      "numbers": {
        "Columns": 4,
        "Length": 4,
        "Rows": 4
      },
      "stored": "",
      "toggles": {},
      "type": "State",
      "x": 290.0,
      "y": 18.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "group": 9,
      "id": 5,
      "inputLabels": {},
      "inputs": {
        "a": "",
        "b": ""
      },
      "labels": {},
      "name": "Add the round key",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Allow different lengths": false
      },
      "type": "XOR",
      "x": 290.0,
      "y": 17.0
    },
    {
      "choices": {},
      "group": 9,
      "id": 6,
      "inputLabels": {},
      "inputs": {
        "s": "",
        "table": "0e040d01020f0b08030a060c05090007"
      },
      "labels": {},
      "name": "Heys S-box",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Inverse": false
      },
      "type": "S-box",
      "x": 580.0,
      "y": 19.0
    },
    {
      "choices": {
        "Bits are counted from": "First element, highest bit",
        "First position is": "0",
        "Moves": "Bits",
        "Table tells": "Where each one comes from"
      },
      "group": 9,
      "id": 7,
      "inputLabels": {},
      "inputs": {
        "s": "",
        "table": "0 4 8 12 1 5 9 13 2 6 10 14 3 7 11 15"
      },
      "labels": {},
      "name": "Swap bits between S-boxes",
      "numbers": {},
      "stored": "",
      "toggles": {
        "Inverse": false
      },
      "type": "Permutation",
      "x": 870.0,
      "y": 22.0
    },
    {
      "choices": {},
      "id": 8,
      "inputLabels": {},
      "inputs": {
        "data": ""
      },
      "labels": {},
      "name": "Ciphertext after 3 rounds",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Hex",
      "x": 870.0,
      "y": 84.0
    },
    {
      "choices": {},
      "id": 9,
      "inputLabels": {},
      "inputs": {},
      "labels": {},
      "name": "Three rounds",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Group",
      "x": 580.0,
      "y": 98.0
    },
    {
      "choices": {},
      "group": 9,
      "id": 10,
      "inputLabels": {
        "port 1": "plaintext",
        "port 2": "key"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "plaintext",
        "port 2": "key"
      },
      "numbers": {},
      "stored": "0001",
      "toggles": {},
      "type": "Group Inputs",
      "x": 0.0,
      "y": 92.0
    },
    {
      "choices": {
        "Repeat": "N times"
      },
      "group": 9,
      "id": 11,
      "inputLabels": {
        "port 1": "state"
      },
      "inputs": {
        "port 1": {
          "hex": ""
        },
        "port 10": {
          "hex": ""
        },
        "port 11": {
          "hex": ""
        },
        "port 12": {
          "hex": ""
        },
        "port 13": {
          "hex": ""
        },
        "port 14": {
          "hex": ""
        },
        "port 15": {
          "hex": ""
        },
        "port 16": {
          "hex": ""
        },
        "port 2": {
          "hex": ""
        },
        "port 3": {
          "hex": ""
        },
        "port 4": {
          "hex": ""
        },
        "port 5": {
          "hex": ""
        },
        "port 6": {
          "hex": ""
        },
        "port 7": {
          "hex": ""
        },
        "port 8": {
          "hex": ""
        },
        "port 9": {
          "hex": ""
        }
      },
      "labels": {
        "port 1": "state"
      },
      "numbers": {
        "block size": 16,
        "rounds": 3
      },
      "stored": "00",
      "toggles": {
        "Join all blocks": true,
        "Join all lines": true,
        "Join all rounds": false,
        "Keep a table of rounds": false,
        "Skip failed rounds": false
      },
      "type": "Group Outputs",
      "x": 1160.0,
      "y": 0.0
    },
    {
      "choices": {
        "Type": "State"
      },
      "group": 9,
      "id": 12,
      "inputLabels": {},
      "inputs": {
        "next": "",
        "start": ""
      },
      "labels": {},
      "name": "State from the round before",
      "numbers": {},
      "stored": "",
      "toggles": {},
      "type": "Previous Round",
      "x": 1160.0,
      "y": 104.0
    },
    {
      "choices": {},
      "id": 14,
      "inputLabels": {},
      "inputs": {
        "difference": "0b00",
        "expected": "0606"
      },
      "labels": {},
      "name": "Differential: 0B00 to 0606",
      "numbers": {
        "group": 9,
        "input": 0,
        "pairs": 10000,
        "seed": 1
      },
      "stored": "",
      "toggles": {
        "Every input": false
      },
      "type": "Differential Test",
      "x": 0.0,
      "y": 423.0
    },
    {
      "choices": {},
      "id": 15,
      "inputLabels": {},
      "inputs": {
        "input mask": "0b00",
        "output mask": "0505"
      },
      "labels": {},
      "name": "Linear: 0B00 and 0505",
      "numbers": {
        "group": 9,
        "input": 0,
        "keys": 1,
        "samples": 10000,
        "seed": 1
      },
      "stored": "",
      "toggles": {
        "Every input": false
      },
      "type": "Linear Test",
      "x": 0.0,
      "y": 730.0
    }
  ],
  "pan": {
    "x": 0.0,
    "y": 0.0
  },
  "version": 1,
  "zoom": 1.0
}
)json"},
    };
    return all;
}
