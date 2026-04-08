#pragma once
#include "CoreMinimal.h"
#include "PawnPosition.generated.h"

USTRUCT(BlueprintType)
struct FPawnPosition
{
    GENERATED_USTRUCT_BODY()

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ultra Pawn")
    FVector Location;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ultra Pawn")
    FRotator Rotation;

    UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "Ultra Pawn")
    float ArmLength;

    FPawnPosition()
    {
        Location = FVector();
        Rotation = FRotator();
        ArmLength = 0;
    }

    FString ToString() const
    {
        FString JSONString;
        const TSharedPtr<FJsonObject> JSONObject = MakeShareable(new FJsonObject);
        JSONObject->SetField(TEXT("Location"), MakeShareable(new FJsonValueString(Location.ToString())));
        JSONObject->SetField(TEXT("Rotation"), MakeShareable(new FJsonValueString(Rotation.ToString())));
        JSONObject->SetField(TEXT("ArmLength"), MakeShareable(new FJsonValueNumber(ArmLength)));
        const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> JSONWriter = TJsonWriterFactory<
            TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&JSONString);
        FJsonSerializer::Serialize(JSONObject.ToSharedRef(), JSONWriter);

        return JSONString;
    }
};
